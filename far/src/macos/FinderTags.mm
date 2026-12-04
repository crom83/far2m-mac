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

std::vector<std::wstring> MacFinderTagColorNames()
{
	static const wchar_t *const fallback[MAC_TAG_COLORS] = {
		L"", L"Gray", L"Green", L"Purple", L"Blue", L"Yellow", L"Red", L"Orange"};
	std::vector<std::wstring> names(fallback, fallback + MAC_TAG_COLORS);
	@autoreleasepool {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
		NSArray<NSString *> *labels = [[NSWorkspace sharedWorkspace] fileLabels];
#pragma clang diagnostic pop
		for (NSUInteger i = 1; i < MAC_TAG_COLORS && i < labels.count; ++i) {
			NSData *utf32 = [labels[i] dataUsingEncoding:NSUTF32LittleEndianStringEncoding];
			if (utf32.length) {
				names[i].assign((const wchar_t *)utf32.bytes, utf32.length / sizeof(wchar_t));
			}
		}
	}
	return names;
}

static void WriteTags(const char *path, NSArray *tags)
{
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

void MacFinderTagSet(const std::vector<std::string> &files, int color, bool add)
{
	if (color < 1 || color >= MAC_TAG_COLORS) {
		return;
	}
	@autoreleasepool {
		const auto names = MacFinderTagColorNames();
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
	for (const auto &file : files) {
		removexattr(file.c_str(), TAGS_XATTR, 0);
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
