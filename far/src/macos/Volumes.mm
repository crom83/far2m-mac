/*
Volumes.mm

macOS: Eject from the location menu (Del / Shift+Del on a mountpoint).
Normal eject: NSWorkspace unmountAndEjectDeviceAtURL, the call behind
Finder's Eject, with its own error messages ("The volume can't be ejected
because it's currently in use"). Forced: DiskArbitration, unmount with
kDADiskUnmountOptionForce, then eject the disk if it is ejectable.
*/
#import <AppKit/AppKit.h>
#import <DiskArbitration/DiskArbitration.h>
#include "Volumes.hpp"

namespace {

struct DAResult
{
	dispatch_semaphore_t done = dispatch_semaphore_create(0);
	bool ok = false;
	std::string error;
#if !__has_feature(objc_arc)
	~DAResult() { dispatch_release(done); }
#endif
};

void DADone(DADiskRef disk, DADissenterRef dissenter, void *context)
{
	DAResult *res = (DAResult *)context;
	res->ok = (dissenter == nullptr);
	if (dissenter) {
		CFStringRef str = DADissenterGetStatusString(dissenter);
		char buf[512] = {};
		if (str && CFStringGetCString(str, buf, sizeof(buf), kCFStringEncodingUTF8) && buf[0]) {
			res->error = buf;
		} else {
			res->error = std::string("Disk Arbitration error 0x")
				+ [[NSString stringWithFormat:@"%x", (unsigned)DADissenterGetStatus(dissenter)] UTF8String];
		}
	}
	dispatch_semaphore_signal(res->done);
}

bool ForceEject(NSURL *url, std::string &error)
{
	DASessionRef session = DASessionCreate(kCFAllocatorDefault);
	if (!session) {
		error = "Disk Arbitration is not available";
		return false;
	}
	dispatch_queue_t queue = dispatch_queue_create("far2mac.eject", DISPATCH_QUEUE_SERIAL);
	DASessionSetDispatchQueue(session, queue);

	bool ok = false;
	DADiskRef disk = DADiskCreateFromVolumePath(kCFAllocatorDefault, session, (__bridge CFURLRef)url);
	if (!disk) {
		error = "Not a volume";
	} else {
		DAResult unmounted;
		DADiskUnmount(disk, kDADiskUnmountOptionForce, DADone, &unmounted);
		dispatch_semaphore_wait(unmounted.done, DISPATCH_TIME_FOREVER);
		ok = unmounted.ok;
		error = unmounted.error;

		// Eject the whole disk once its volume is gone, when it is a removable one
		DADiskRef whole = ok ? DADiskCopyWholeDisk(disk) : nullptr;
		if (whole) {
			CFDictionaryRef desc = DADiskCopyDescription(whole);
			const bool ejectable = desc
				&& CFDictionaryGetValue(desc, kDADiskDescriptionMediaEjectableKey) == kCFBooleanTrue;
			if (desc) {
				CFRelease(desc);
			}
			if (ejectable) {
				DAResult ejected;
				DADiskUnmount(whole, kDADiskUnmountOptionWhole | kDADiskUnmountOptionForce, DADone, &ejected);
				dispatch_semaphore_wait(ejected.done, DISPATCH_TIME_FOREVER);
				if (ejected.ok) {
					DAResult e2;
					DADiskEject(whole, kDADiskEjectOptionDefault, DADone, &e2);
					dispatch_semaphore_wait(e2.done, DISPATCH_TIME_FOREVER);
				}
			}
			CFRelease(whole);
		}
		CFRelease(disk);
	}
	DASessionSetDispatchQueue(session, nullptr);
	CFRelease(session);
#if !__has_feature(objc_arc)
	dispatch_release(queue);
#endif
	return ok;
}

} // namespace

bool MacEjectVolume(const char *path, bool force, std::string &error, bool &busy)
{
	busy = false;
	@autoreleasepool {
		NSString *ns_path = [[NSFileManager defaultManager]
			stringWithFileSystemRepresentation:path length:strlen(path)];
		NSURL *url = ns_path ? [NSURL fileURLWithPath:ns_path isDirectory:YES] : nil;
		if (!url) {
			error = "Invalid path";
			return false;
		}
		if (force) {
			return ForceEject(url, error);
		}
		NSError *err = nil;
		if ([[NSWorkspace sharedWorkspace] unmountAndEjectDeviceAtURL:url error:&err]) {
			return true;
		}
		// fBsyErr: open files; NSWorkspace says only "OSStatus error -47"
		busy = err && [err.domain isEqualToString:NSOSStatusErrorDomain] && err.code == fBsyErr;
		const char *msg = err ? err.localizedDescription.UTF8String : nullptr;
		error = msg ? msg : "Unknown error";
		return false;
	}
}
