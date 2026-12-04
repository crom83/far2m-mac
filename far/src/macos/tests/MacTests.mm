/*
MacTests.mm

far2macos_tests: tests of far2mac's macOS parts that need no far running
(Finder tags, the Spotlight command, the folder watcher, volume eject).
Run by ctest and in CI after the build: `ctest --test-dir _build -R macos`.
A test that needs something the machine lacks (hdiutil) says SKIP.
*/
#import <AppKit/AppKit.h>
#include <sys/xattr.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdio.h>
#include <string>
#include <vector>
#include <functional>

#include "../FinderTags.hpp"
#include "../SpotlightQuery.hpp"
#include "../Volumes.hpp"
#include "FSNotify.h"

static int g_failed = 0, g_checks = 0;

#define CHECK(cond) do { ++g_checks; if (!(cond)) { ++g_failed; \
	fprintf(stderr, "  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)
#define CHECK_EQ(a, b) do { ++g_checks; auto _a = (a); auto _b = (b); if (!(_a == _b)) { ++g_failed; \
	fprintf(stderr, "  FAIL %s:%d: %s == %s\n", __FILE__, __LINE__, #a, #b); } } while (0)

static std::string g_tmp;

static std::string NewFile(const char *name)
{
	const std::string path = g_tmp + "/" + name;
	FILE *f = fopen(path.c_str(), "w");
	if (f) {
		fputs("x", f);
		fclose(f);
	}
	return path;
}

static std::string ToUTF8(const std::wstring &w)
{
	NSString *s = [[NSString alloc] initWithBytes:w.data() length:w.size() * sizeof(wchar_t)
		encoding:NSUTF32LittleEndianStringEncoding];
	return s.UTF8String ?: "";
}

// Bits 1-3 of the Finder flags: the pre-tags label color; -1 without FinderInfo
static int FinderInfoLabel(const std::string &path)
{
	unsigned char info[32];
	if (getxattr(path.c_str(), XATTR_FINDERINFO_NAME, info, sizeof(info), 0, 0) != (ssize_t)sizeof(info)) {
		return -1;
	}
	return (info[9] >> 1) & 7;
}

static NSArray *RawTags(const std::string &path)
{
	char buf[4096];
	const ssize_t n = getxattr(path.c_str(), "com.apple.metadata:_kMDItemUserTags", buf, sizeof(buf), 0, 0);
	if (n <= 0) {
		return @[];
	}
	id plist = [NSPropertyListSerialization propertyListWithData:[NSData dataWithBytes:buf length:n]
		options:0 format:nil error:nil];
	return [plist isKindOfClass:[NSArray class]] ? plist : @[];
}

// sh's view of a command: each argument of the command after "mdfind", one per line
static std::vector<std::string> ShellArgs(const std::wstring &cmd)
{
	std::string s = ToUTF8(cmd);
	const std::string tail = " 2>/dev/null";
	if (s.size() >= tail.size() && s.compare(s.size() - tail.size(), tail.size(), tail) == 0) {
		s.resize(s.size() - tail.size());
	}
	s.replace(0, strlen("mdfind"), "printf '%s\\n'");
	std::vector<std::string> args;
	FILE *p = popen(s.c_str(), "r");
	if (!p) {
		return args;
	}
	char line[4096];
	while (fgets(line, sizeof(line), p)) {
		std::string a = line;
		if (!a.empty() && a.back() == '\n') {
			a.pop_back();
		}
		args.push_back(a);
	}
	pclose(p);
	return args;
}

static void TestSpotlightCommand()
{
	CHECK_EQ(MacSpotlightCommand(MAC_SPOTLIGHT_BY_NAME, L"report", L"", L""),
		std::wstring(L"mdfind -name 'report' 2>/dev/null"));
	CHECK_EQ(MacSpotlightCommand(MAC_SPOTLIGHT_BY_CONTENT, L"  budget 2026 ", L"", L"/Users/me"),
		std::wstring(L"mdfind -onlyin '/Users/me' 'budget 2026' 2>/dev/null"));
	CHECK_EQ(MacSpotlightCommand(MAC_SPOTLIGHT_BY_TAG, L"", L"Red", L""),
		std::wstring(L"mdfind 'kMDItemUserTags == \"Red\"' 2>/dev/null"));
	CHECK_EQ(MacSpotlightCommand(MAC_SPOTLIGHT_BY_TAG, L"plan", L"Лиловый", L""),
		std::wstring(L"mdfind 'kMDItemUserTags == \"Лиловый\" && kMDItemFSName == \"*plan*\"cd' 2>/dev/null"));
	CHECK(MacSpotlightCommand(MAC_SPOTLIGHT_BY_NAME, L"   ", L"", L"/").empty());
	CHECK(MacSpotlightCommand(MAC_SPOTLIGHT_BY_TAG, L"x", L"", L"/").empty());

	// What sh passes on: apostrophes, quotes, spaces, $ and backslashes intact
	auto args = ShellArgs(MacSpotlightCommand(MAC_SPOTLIGHT_BY_NAME, L"it's \"$HOME\" \\n", L"", L"/tmp/a b'c"));
	CHECK_EQ(args.size(), (size_t)4);
	if (args.size() == 4) {
		CHECK_EQ(args[0], std::string("-onlyin"));
		CHECK_EQ(args[1], std::string("/tmp/a b'c"));
		CHECK_EQ(args[2], std::string("-name"));
		CHECK_EQ(args[3], std::string("it's \"$HOME\" \\n"));
	}
	args = ShellArgs(MacSpotlightCommand(MAC_SPOTLIGHT_BY_TAG, L"a\"b", L"My \"tag\"", L""));
	CHECK_EQ(args.size(), (size_t)1);
	if (args.size() == 1) {
		CHECK_EQ(args[0], std::string("kMDItemUserTags == \"My \\\"tag\\\"\" && kMDItemFSName == \"*a\\\"b*\"cd"));
	}
}

static void TestTagNames()
{
	const auto names = MacFinderTagColorNames();
	CHECK_EQ(names.size(), (size_t)MAC_TAG_COLORS);
	for (int c = 1; c < MAC_TAG_COLORS && c < (int)names.size(); ++c) {
		CHECK(!names[c].empty());
	}
}

static void TestTagsReadWrite()
{
	const auto names = MacFinderTagColorNames();
	const std::string f = NewFile("tags.txt");

	auto info = MacFinderTagsRead(f.c_str());
	CHECK_EQ((int)info.count, 0);
	CHECK_EQ(MacFinderTagColors(f.c_str()), 0u);
	CHECK_EQ(FinderInfoLabel(f), -1);

	MacFinderTagSet({f}, 6, true, names); // red
	info = MacFinderTagsRead(f.c_str());
	CHECK_EQ((int)info.count, 1);
	CHECK_EQ((int)info.first_color, 6);
	CHECK_EQ(FinderInfoLabel(f), 6);
	NSArray *raw = RawTags(f);
	CHECK_EQ((int)raw.count, 1);
	CHECK([raw.firstObject hasSuffix:@"\n6"]);

	MacFinderTagSet({f}, 6, true, names); // again: no duplicate
	CHECK_EQ((int)MacFinderTagsRead(f.c_str()).count, 1);

	MacFinderTagSet({f}, 4, true, names); // + blue: the label follows the last tag
	info = MacFinderTagsRead(f.c_str());
	CHECK_EQ((int)info.count, 2);
	CHECK_EQ((int)info.first_color, 6);
	CHECK_EQ(MacFinderTagColors(f.c_str()), (1u << 6) | (1u << 4));
	CHECK_EQ(FinderInfoLabel(f), 4);

	MacFinderTagSet({f}, 6, false, names); // - red
	info = MacFinderTagsRead(f.c_str());
	CHECK_EQ((int)info.count, 1);
	CHECK_EQ((int)info.first_color, 4);
	CHECK_EQ(FinderInfoLabel(f), 4);

	MacFinderTagSet({f}, 2, true, names); // + green
	CHECK_EQ(FinderInfoLabel(f), 2);
	MacFinderTagSet({f}, 2, false, names); // - green: back to blue
	CHECK_EQ(FinderInfoLabel(f), 4);

	MacFinderTagsClear({f});
	CHECK_EQ((int)MacFinderTagsRead(f.c_str()).count, 0);
	CHECK_EQ(FinderInfoLabel(f), -1); // nothing else was in FinderInfo: removed

	// Several files at once, one of them already tagged
	const std::string g = NewFile("tags2.txt"), h = NewFile("tags3.txt");
	MacFinderTagSet({g}, 3, true, names);
	MacFinderTagSet({g, h}, 3, true, names);
	CHECK_EQ((int)MacFinderTagsRead(g.c_str()).count, 1);
	CHECK_EQ((int)MacFinderTagsRead(h.c_str()).first_color, 3);
	MacFinderTagsClear({g, h});

	// A tag without a color (custom) counts but has no color
	const std::string k = NewFile("custom.txt");
	[[NSURL fileURLWithPath:@(k.c_str())] setResourceValue:@[@"far2mac test tag without color"]
		forKey:NSURLTagNamesKey error:nil];
	info = MacFinderTagsRead(k.c_str());
	CHECK_EQ((int)info.count, 1);
	CHECK_EQ((int)info.first_color, 0);
}

// Tags written by the system (as Finder does) and by far2mac look the same, when the
// system knows the color names (it may not on a fresh CI machine: then skipped)
static void TestTagsLikeSystem()
{
	const auto names = MacFinderTagColorNames();
	const std::string sys = NewFile("by-system.txt"), far = NewFile("by-far.txt");
	NSString *blue = @(ToUTF8(names[4]).c_str()), *green = @(ToUTF8(names[2]).c_str());
	[[NSURL fileURLWithPath:@(sys.c_str())] setResourceValue:@[blue, green] forKey:NSURLTagNamesKey error:nil];
	if (MacFinderTagColors(sys.c_str()) != ((1u << 4) | (1u << 2))) {
		printf("  SKIP tags like system: the system gives no colors to %s, %s\n", blue.UTF8String, green.UTF8String);
		return;
	}
	MacFinderTagSet({far}, 4, true, names);
	MacFinderTagSet({far}, 2, true, names);
	CHECK([RawTags(sys) isEqualToArray:RawTags(far)]);
	CHECK_EQ(FinderInfoLabel(sys), FinderInfoLabel(far));
}

static bool WaitFor(const std::function<bool()> &cond, double seconds)
{
	for (double t = 0; t < seconds; t+= 0.05) {
		if (cond()) {
			return true;
		}
		usleep(50000);
	}
	return cond();
}

static void TestFolderWatch()
{
	const std::string dir = g_tmp + "/watch";
	mkdir(dir.c_str(), 0755);
	mkdir((dir + "/sub").c_str(), 0755);
	const std::string file = dir + "/f", deep = dir + "/sub/g";
	close(open(file.c_str(), O_CREAT | O_WRONLY, 0644));
	close(open(deep.c_str(), O_CREAT | O_WRONLY, 0644));
	usleep(500000); // let FSEvents pass the creations above

	std::unique_ptr<IFSNotify> n(IFSNotify_Create(dir, false, FSNW_NAMES_AND_STATS));
	usleep(300000);
	CHECK(!n->Check());
	setxattr(deep.c_str(), "far2mac.test", "1", 1, 0, 0); // deeper: not this folder's business
	CHECK(!WaitFor([&] { return n->Check(); }, 1.5));
	setxattr(file.c_str(), "far2mac.test", "1", 1, 0, 0); // a tag change looks like this
	CHECK(WaitFor([&] { return n->Check(); }, 5));

	n.reset(IFSNotify_Create(dir, false, FSNW_NAMES_AND_STATS));
	usleep(300000);
	setxattr((dir + "/sub").c_str(), "far2mac.test", "1", 1, 0, 0); // a subfolder's own tags
	CHECK(WaitFor([&] { return n->Check(); }, 5));
}

static std::string Run(const std::string &cmd)
{
	std::string out;
	FILE *p = popen(cmd.c_str(), "r");
	if (p) {
		char buf[1024];
		while (fgets(buf, sizeof(buf), p)) {
			out+= buf;
		}
		if (pclose(p) != 0) {
			out = "\x01" + out;
		}
	}
	return out;
}

static void TestEject()
{
	const std::string dmg = g_tmp + "/eject.dmg", vol = "/Volumes/far2macEjectTest";
	if (!Run("hdiutil create -size 4m -fs APFS -volname far2macEjectTest -quiet '" + dmg + "' 2>&1").empty()
			|| !Run("hdiutil attach -nobrowse -quiet '" + dmg + "' 2>&1").empty()) {
		printf("  SKIP eject: hdiutil cannot create or attach a disk image here\n");
		return;
	}
	std::string error;
	bool busy = true;
	CHECK(MacEjectVolume(vol.c_str(), false, error, busy));
	CHECK(!busy);
	CHECK(access(vol.c_str(), F_OK) != 0);

	Run("hdiutil attach -nobrowse -quiet '" + dmg + "' 2>&1");
	const int fd = open((vol + "/busy").c_str(), O_CREAT | O_WRONLY, 0644); // keeps it busy
	CHECK(fd >= 0);
	CHECK(!MacEjectVolume(vol.c_str(), false, error, busy));
	CHECK(busy);
	CHECK(MacEjectVolume(vol.c_str(), true, error, busy)); // forced
	if (fd >= 0) {
		close(fd);
	}
	CHECK(access(vol.c_str(), F_OK) != 0);

	CHECK(!MacEjectVolume("/Volumes/far2mac no such volume", false, error, busy));
	CHECK(!error.empty());
	Run("hdiutil detach -quiet -force '" + vol + "' 2>/dev/null");
}

int main()
{
	@autoreleasepool {
		char tmpl[] = "/tmp/far2mac-tests-XXXXXX";
		if (!mkdtemp(tmpl)) {
			perror("mkdtemp");
			return 2;
		}
		char real[PATH_MAX];
		g_tmp = realpath(tmpl, real) ? real : tmpl;

		const struct { const char *name; void (*fn)(); } tests[] = {
			{"spotlight command", TestSpotlightCommand},
			{"tag names", TestTagNames},
			{"tags read/write", TestTagsReadWrite},
			{"tags like system", TestTagsLikeSystem},
			{"folder watch", TestFolderWatch},
			{"eject", TestEject},
		};
		for (const auto &t : tests) {
			const int failed_before = g_failed;
			printf("%s\n", t.name);
			t.fn();
			printf("  %s\n", g_failed == failed_before ? "ok" : "FAILED");
		}
		Run("rm -rf '" + g_tmp + "'");
		printf("%d checks, %d failed\n", g_checks, g_failed);
		return g_failed ? 1 : 0;
	}
}
