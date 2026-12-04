/*
services.mm

macOS Services menu: "Open in far2mac" in Finder's context menu, for files
and folders. LaunchServices leaves apps that claim any file (public.item)
out of "Open With" for files, so this is how a file reaches far2mac from
Finder's menu; a service may take any file. The handler is the NSMessage
named in Info.plist's NSServices.
*/
#import <AppKit/AppKit.h>
#include <string>
#include <vector>
#include "services.h"

static void (*s_open_paths)(const char *const *paths, int count) = nullptr;

@interface Far2macServicesProvider : NSObject
- (void)openInFar2mac:(NSPasteboard *)pboard userData:(NSString *)userData error:(NSString **)error;
@end

@implementation Far2macServicesProvider
- (void)openInFar2mac:(NSPasteboard *)pboard userData:(NSString *)userData error:(NSString **)error
{
	NSArray<NSURL *> *urls = [pboard readObjectsForClasses:@[ [NSURL class] ]
		options:@{ NSPasteboardURLReadingFileURLsOnlyKey : @YES }];
	std::vector<std::string> paths;
	for (NSURL *url in urls) {
		const char *path = url.fileSystemRepresentation;
		if (path) {
			paths.emplace_back(path);
		}
	}
	if (paths.empty() || !s_open_paths) {
		if (error) {
			*error = @"No files to open";
		}
		return;
	}
	std::vector<const char *> ptrs;
	for (const auto &path : paths) {
		ptrs.emplace_back(path.c_str());
	}
	s_open_paths(ptrs.data(), (int)ptrs.size());
}
@end

void MacRegisterServices(void (*open_paths)(const char *const *paths, int count))
{
	static Far2macServicesProvider *s_provider = nil;
	s_open_paths = open_paths;
	if (!s_provider) {
		s_provider = [[Far2macServicesProvider alloc] init];
		[NSApp setServicesProvider:s_provider];
		NSUpdateDynamicServices();
	}
}
