/*
FinderTags.mm

macOS: Finder tags, see FinderTags.hpp. The attribute is read and written
directly: a tag keeps its color as "Name\nN" whatever the user's language,
and reading needs no Cocoa, so it runs in far's threads.
*/
#import <AppKit/AppKit.h>
#include <sys/xattr.h>
#include "FinderTags.hpp"

static const char TAGS_XATTR[] = "com.apple.metadata:_kMDItemUserTags";

// The tags of a file as "Name\nN" strings; nil if none or unreadable
static CFArrayRef CopyTags(const char *path)
{
	char stack_buf[1024];
	ssize_t len = getxattr(path, TAGS_XATTR, stack_buf, sizeof(stack_buf), 0, 0);
	std::vector<char> heap_buf;
	const char *buf = stack_buf;
	if (len < 0 && errno == ERANGE) {
		len = getxattr(path, TAGS_XATTR, nullptr, 0, 0, 0);
		if (len > 0) {
			heap_buf.resize(len);
			len = getxattr(path, TAGS_XATTR, heap_buf.data(), heap_buf.size(), 0, 0);
			buf = heap_buf.data();
		}
	}
	if (len <= 0) {
		return nullptr;
	}
	CFDataRef data = CFDataCreateWithBytesNoCopy(kCFAllocatorDefault, (const UInt8 *)buf, len, kCFAllocatorNull);
	if (!data) {
		return nullptr;
	}
	CFPropertyListRef plist = CFPropertyListCreateWithData(kCFAllocatorDefault, data, kCFPropertyListImmutable, nullptr, nullptr);
	CFRelease(data);
	if (plist && CFGetTypeID(plist) != CFArrayGetTypeID()) {
		CFRelease(plist);
		plist = nullptr;
	}
	return (CFArrayRef)plist;
}

static int TagColor(CFStringRef tag)
{
	if (!tag || CFGetTypeID(tag) != CFStringGetTypeID()) {
		return -1;
	}
	const CFIndex len = CFStringGetLength(tag);
	if (len >= 2 && CFStringGetCharacterAtIndex(tag, len - 2) == '\n') {
		const UniChar c = CFStringGetCharacterAtIndex(tag, len - 1);
		if (c >= '0' && c <= '7') {
			return c - '0';
		}
	}
	return 0;
}

MacFinderTagsInfo MacFinderTagsRead(const char *path)
{
	MacFinderTagsInfo info;
	CFArrayRef tags = CopyTags(path);
	if (!tags) {
		return info;
	}
	const CFIndex n = CFArrayGetCount(tags);
	info.count = (uint8_t)std::min<CFIndex>(n, 255);
	for (CFIndex i = 0; i < n; ++i) {
		const int color = TagColor((CFStringRef)CFArrayGetValueAtIndex(tags, i));
		if (color > 0) {
			info.first_color = (uint8_t)color;
			break;
		}
	}
	CFRelease(tags);
	return info;
}

unsigned MacFinderTagColors(const char *path)
{
	unsigned colors = 0;
	CFArrayRef tags = CopyTags(path);
	if (tags) {
		for (CFIndex i = 0, n = CFArrayGetCount(tags); i < n; ++i) {
			const int color = TagColor((CFStringRef)CFArrayGetValueAtIndex(tags, i));
			if (color > 0) {
				colors|= 1u << color;
			}
		}
		CFRelease(tags);
	}
	return colors;
}

static std::wstring ToWide(NSString *s)
{
	NSData *utf32 = [s dataUsingEncoding:NSUTF32LittleEndianStringEncoding];
	return std::wstring((const wchar_t *)utf32.bytes, utf32.length / sizeof(wchar_t));
}

// A tag is its name: Finder's catalog maps names to colors, and a name it does not
// know is another tag, even with the same color (writing "Purple" next to Finder's
// "Лиловый" makes two purple tags). The catalog has no API, but the system fills in
// the colors when tags are set by name: so set the candidate names (Finder's favorite
// tags, then AppKit's color names) on a scratch file and read back their colors.
std::vector<std::wstring> MacFinderTagColorNames()
{
	static const wchar_t *const fallback[MAC_TAG_COLORS] = {
		L"", L"Gray", L"Green", L"Purple", L"Blue", L"Yellow", L"Red", L"Orange"};
	std::vector<std::wstring> names(MAC_TAG_COLORS);
	@autoreleasepool {
		NSMutableArray<NSString *> *candidates = [NSMutableArray array];
		NSArray *favorites = [[NSUserDefaults standardUserDefaults]
			persistentDomainForName:@"com.apple.finder"][@"FavoriteTagNames"];
		for (id name in favorites) {
			if ([name isKindOfClass:[NSString class]] && [name length] && ![candidates containsObject:name]) {
				[candidates addObject:name];
			}
		}
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
		for (NSString *name in [[NSWorkspace sharedWorkspace] fileLabels]) {
#pragma clang diagnostic pop
			if (name.length && ![candidates containsObject:name]) {
				[candidates addObject:name];
			}
		}

		NSString *probe = [NSTemporaryDirectory() stringByAppendingPathComponent:
			[NSString stringWithFormat:@"far2mac-tags-%d", getpid()]];
		if (candidates.count && [[NSData data] writeToFile:probe atomically:NO]) {
			[[NSURL fileURLWithPath:probe] setResourceValue:candidates forKey:NSURLTagNamesKey error:nil];
			CFArrayRef tags = CopyTags(probe.fileSystemRepresentation);
			if (tags) {
				for (CFIndex i = 0, n = CFArrayGetCount(tags); i < n; ++i) {
					CFStringRef tag = (CFStringRef)CFArrayGetValueAtIndex(tags, i);
					const int color = TagColor(tag);
					if (color > 0 && names[color].empty()) {
						NSString *s = (__bridge NSString *)tag;
						NSRange nl = [s rangeOfString:@"\n" options:NSBackwardsSearch];
						names[color] = ToWide(nl.location != NSNotFound ? [s substringToIndex:nl.location] : s);
					}
				}
				CFRelease(tags);
			}
			[[NSFileManager defaultManager] removeItemAtPath:probe error:nil];
		}
	}
	for (int i = 1; i < MAC_TAG_COLORS; ++i) {
		if (names[i].empty()) {
			names[i] = fallback[i];
		}
	}
	return names;
}

// The pre-tags label: a color in bits 1-3 of the Finder flags (big-endian, bytes 8-9 of
// com.apple.FinderInfo). Finder keeps it equal to the color of the last tag; left behind,
// Finder shows it as one more tag (a second blue dot after adding green to blue).
static void SyncFinderInfoLabel(const char *path, NSArray *tags)
{
	int color = 0;
	for (id tag in tags) {
		const int c = TagColor((__bridge CFStringRef)tag);
		if (c > 0) {
			color = c;
		}
	}
	unsigned char info[32] = {};
	const ssize_t len = getxattr(path, XATTR_FINDERINFO_NAME, info, sizeof(info), 0, 0);
	if (len != (ssize_t)sizeof(info) && len >= 0) {
		return; // unexpected size: leave it alone
	}
	const unsigned char flags = (info[9] & ~0x0E) | (color << 1);
	if (len < 0 && color == 0) {
		return;
	}
	if (len >= 0 && flags == info[9]) {
		return;
	}
	info[9] = flags;
	bool empty = true;
	for (unsigned char b : info) {
		if (b) {
			empty = false;
			break;
		}
	}
	if (empty) {
		removexattr(path, XATTR_FINDERINFO_NAME, 0);
	} else {
		setxattr(path, XATTR_FINDERINFO_NAME, info, sizeof(info), 0, 0);
	}
}

static void WriteTags(const char *path, NSArray *tags)
{
	SyncFinderInfoLabel(path, tags);
	if (tags.count == 0) {
		removexattr(path, TAGS_XATTR, 0);
		return;
	}
	NSData *data = [NSPropertyListSerialization dataWithPropertyList:tags
		format:NSPropertyListBinaryFormat_v1_0 options:0 error:nil];
	if (data) {
		setxattr(path, TAGS_XATTR, data.bytes, data.length, 0, 0);
	}
}

void MacFinderTagSet(const std::vector<std::string> &files, int color, bool add,
	const std::vector<std::wstring> &names)
{
	if (color < 1 || color >= MAC_TAG_COLORS || names.size() < MAC_TAG_COLORS) {
		return;
	}
	@autoreleasepool {
		NSString *name = [[NSString alloc] initWithBytes:names[color].data()
			length:names[color].size() * sizeof(wchar_t) encoding:NSUTF32LittleEndianStringEncoding];
		NSString *new_tag = [NSString stringWithFormat:@"%@\n%d", name, color];
		for (const auto &file : files) {
			NSMutableArray *tags = [NSMutableArray array];
			bool had = false;
			CFArrayRef old_tags = CopyTags(file.c_str());
			if (old_tags) {
				for (CFIndex i = 0, n = CFArrayGetCount(old_tags); i < n; ++i) {
					CFStringRef tag = (CFStringRef)CFArrayGetValueAtIndex(old_tags, i);
					if (TagColor(tag) == color) {
						had = true;
						if (!add) {
							continue;
						}
					}
					[tags addObject:(__bridge id)tag];
				}
				CFRelease(old_tags);
			}
			if (add && !had) {
				[tags addObject:new_tag];
			}
			if (add != had) {
				WriteTags(file.c_str(), tags);
			}
		}
#if !__has_feature(objc_arc)
		[name release];
#endif
	}
}

void MacFinderTagsClear(const std::vector<std::string> &files)
{
	@autoreleasepool {
		for (const auto &file : files) {
			WriteTags(file.c_str(), @[]);
		}
	}
}

uint32_t MacFinderTagRGB(int color)
{
	// Finder's tag colors (0xRRGGBB)
	static const uint32_t rgb[MAC_TAG_COLORS] = {
		0x000000, 0x9A9A9F, 0x45C54A, 0xBD6BDB, 0x3B8FF6, 0xF7CB3E, 0xF64F4F, 0xF5A033};
	if (color <= 0 || color >= MAC_TAG_COLORS) {
		return 0;
	}
	const uint32_t c = rgb[color]; // far's truecolor is 0xBBGGRR (WinPortRGB)
	return ((c & 0xFF) << 16) | (c & 0xFF00) | ((c >> 16) & 0xFF);
}
