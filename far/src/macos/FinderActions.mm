/*
FinderActions.mm

macOS: Finder actions for far's Finder menu (Files menu > Finder tools).
Show in Finder: NSWorkspace, as "Show in Enclosing Folder". Get Info has
no API: Finder's AppleScript "open information window", run on the main
thread (NSAppleScript is not thread-safe), without waiting for it.
*/
#import <AppKit/AppKit.h>
#include "FinderActions.hpp"

static NSString *ToNS(const std::string &path)
{
	return [[NSFileManager defaultManager] stringWithFileSystemRepresentation:path.c_str() length:path.size()];
}

void MacRevealInFinder(const std::vector<std::string> &files, const std::string &folder)
{
	@autoreleasepool {
		if (files.empty()) {
			NSString *dir = ToNS(folder);
			if (dir) {
				[[NSWorkspace sharedWorkspace] selectFile:nil inFileViewerRootedAtPath:dir];
			}
			return;
		}
		NSMutableArray<NSURL *> *urls = [NSMutableArray array];
		for (const auto &file : files) {
			NSString *path = ToNS(file);
			if (path) {
				[urls addObject:[NSURL fileURLWithPath:path]];
			}
		}
		[[NSWorkspace sharedWorkspace] activateFileViewerSelectingURLs:urls];
	}
}

// The AirDrop sharing service: its own window, no anchor view needed (the
// Share picker would need one). Deprecated in favour of the picker, still works.
void MacAirDrop(const std::vector<std::string> &files, const std::string &folder)
{
	@autoreleasepool {
		NSMutableArray<NSURL *> *urls = [NSMutableArray array];
		for (const auto &item : files.empty() ? std::vector<std::string>{folder} : files) {
			NSString *path = ToNS(item);
			if (path) {
				[urls addObject:[NSURL fileURLWithPath:path]];
			}
		}
		NSArray<NSURL *> *items = [urls copy];
		dispatch_async(dispatch_get_main_queue(), ^{
			@autoreleasepool {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
				NSSharingService *airdrop = [NSSharingService sharingServiceNamed:NSSharingServiceNameSendViaAirDrop];
#pragma clang diagnostic pop
				if (airdrop && [airdrop canPerformWithItems:items]) {
					[NSApp activateIgnoringOtherApps:YES];
					[airdrop performWithItems:items];
				} else {
					NSLog(@"far2mac AirDrop: not available for %@", items);
				}
			}
		});
#if !__has_feature(objc_arc)
		[items release];
#endif
	}
}

// As Finder's "New Terminal at Folder": Terminal opens a folder it is given in a new
// window, cd'ed there
void MacOpenInTerminal(const std::string &folder)
{
	@autoreleasepool {
		NSString *path = ToNS(folder);
		NSURL *terminal = [[NSWorkspace sharedWorkspace] URLForApplicationWithBundleIdentifier:@"com.apple.Terminal"];
		if (!path || !terminal) {
			return;
		}
		NSWorkspaceOpenConfiguration *config = [NSWorkspaceOpenConfiguration configuration];
		config.activates = YES;
		[[NSWorkspace sharedWorkspace] openURLs:@[ [NSURL fileURLWithPath:path isDirectory:YES] ]
			withApplicationAtURL:terminal configuration:config
			completionHandler:^(NSRunningApplication *app, NSError *error) {
				if (error) {
					NSLog(@"far2mac Open in Terminal: %@", error);
				}
			}];
	}
}

static NSString *AppleScriptString(NSString *s)
{
	s = [s stringByReplacingOccurrencesOfString:@"\\" withString:@"\\\\"];
	s = [s stringByReplacingOccurrencesOfString:@"\"" withString:@"\\\""];
	return [NSString stringWithFormat:@"\"%@\"", s];
}

void MacFinderGetInfo(const std::vector<std::string> &files, const std::string &folder)
{
	@autoreleasepool {
		NSMutableString *script = [NSMutableString stringWithString:@"tell application \"Finder\"\n"];
		const std::vector<std::string> &items = files.empty() ? std::vector<std::string>{folder} : files;
		for (const auto &item : items) {
			NSString *path = ToNS(item);
			if (path) {
				[script appendFormat:@"open information window of (POSIX file %@ as alias)\n", AppleScriptString(path)];
			}
		}
		[script appendString:@"activate\nend tell\n"];
		NSString *source = [script copy];
		dispatch_async(dispatch_get_main_queue(), ^{
			@autoreleasepool {
				NSDictionary *error = nil;
				NSAppleScript *as = [[NSAppleScript alloc] initWithSource:source];
				if (![as executeAndReturnError:&error]) {
					NSLog(@"far2mac Get Info: %@", error);
				}
#if !__has_feature(objc_arc)
				[as release];
#endif
			}
		});
#if !__has_feature(objc_arc)
		[source release];
#endif
	}
}
