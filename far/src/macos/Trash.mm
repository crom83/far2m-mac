/*
Trash.mm

macOS: NSFileManager's trashItemAtURL, the call Finder's "Move to Trash"
uses: the item goes to the Trash of its own volume and "Put Back" in Finder
returns it. Thread-safe, so far calls it from its own thread.
*/
#import <Foundation/Foundation.h>
#include "Trash.hpp"

bool MacMoveToTrash(const char *path, std::string &error)
{
	@autoreleasepool {
		NSString *ns_path = [[NSFileManager defaultManager]
			stringWithFileSystemRepresentation:path length:strlen(path)];
		NSURL *url = ns_path ? [NSURL fileURLWithPath:ns_path] : nil;
		if (!url) {
			error = "Invalid path";
			return false;
		}
		NSError *err = nil;
		if ([[NSFileManager defaultManager] trashItemAtURL:url resultingItemURL:nil error:&err]) {
			return true;
		}
		const char *msg = err ? err.localizedDescription.UTF8String : nullptr;
		error = msg ? msg : "Unknown error";
		return false;
	}
}
