// macOS: files on the general pasteboard, the same way Finder puts them there
// (one file URL per item), so Cmd+C / Cmd+V work between far2m panels and Finder.
// far's core (far/src/macos/FinderIntegration.cpp) looks these functions up with dlsym.
#include <wx/wx.h>
#include <string>
#include <vector>
#include <string.h>
#include <stdlib.h>
#import <AppKit/AppKit.h>
#include "../CallInMain.h"

// files: '\0'-separated list ending with an empty string; text: UTF-8 text
// for apps that take only text (Finder gives them the file names too).
static bool PutFiles(const std::vector<std::string> &files, const std::string &text)
{
	@autoreleasepool {
		NSMutableArray<NSPasteboardItem *> *items = [NSMutableArray array];
		for (const auto &f : files) {
			NSURL *url = [NSURL fileURLWithPath:[NSString stringWithUTF8String:f.c_str()]];
			if (!url) {
				continue;
			}
			NSPasteboardItem *item = [[NSPasteboardItem alloc] init];
			[item setString:url.absoluteString forType:NSPasteboardTypeFileURL];
			if (items.count == 0 && !text.empty()) {
				[item setString:[NSString stringWithUTF8String:text.c_str()] forType:NSPasteboardTypeString];
			}
			[items addObject:item];
		}
		if (items.count == 0) {
			return false;
		}
		NSPasteboard *pb = [NSPasteboard generalPasteboard];
		[pb clearContents];
		return [pb writeObjects:items] ? true : false;
	}
}

static std::string GetFiles()
{
	std::string out;
	@autoreleasepool {
		NSArray<NSURL *> *urls = [[NSPasteboard generalPasteboard]
			readObjectsForClasses:@[ [NSURL class] ]
			options:@{ NSPasteboardURLReadingFileURLsOnlyKey : @YES }];
		for (NSURL *url in urls) {
			const char *path = url.path.fileSystemRepresentation;
			if (path && *path) {
				out+= path;
				out+= '\0';
			}
		}
	}
	return out;
}

extern "C" __attribute__ ((visibility("default"))) bool Far2mMacPasteboardSetFiles(const char *files, const char *text)
{
	std::vector<std::string> list;
	for (const char *p = files; p && *p; p+= strlen(p) + 1) {
		list.emplace_back(p);
	}
	std::string txt = text ? text : "";
	if (wxIsMainThread()) {
		return PutFiles(list, txt);
	}
	return CallInMain<bool>(std::bind(PutFiles, std::cref(list), std::cref(txt)));
}

// malloc'ed '\0'-separated list ending with an empty string, nullptr if the
// pasteboard holds no files
extern "C" __attribute__ ((visibility("default"))) char *Far2mMacPasteboardGetFiles()
{
	std::string files = wxIsMainThread() ? GetFiles() : CallInMain<std::string>(GetFiles);
	if (files.empty()) {
		return nullptr;
	}
	char *out = (char *)malloc(files.size() + 1);
	if (out) {
		memcpy(out, files.data(), files.size());
		out[files.size()] = 0;
	}
	return out;
}
