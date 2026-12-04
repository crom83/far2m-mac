#import <Foundation/Foundation.h>
#import <Cocoa/Cocoa.h>
#import <UserNotifications/UserNotifications.h>
#include <AvailabilityMacros.h>

#if __has_feature(objc_arc)
# define FAR2M_AUTORELEASE(x) (x)
#else
# define FAR2M_AUTORELEASE(x) [(x) autorelease]
#endif

// NSUserNotification: deprecated since macOS 11, used only when the app may
// not post through UserNotifications (e.g. not a signed .app bundle)
static void LegacyNotify(NSString *nsTitle, NSString *nsText)
{
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
	NSUserNotification *userNotification = FAR2M_AUTORELEASE([[NSUserNotification alloc] init]);
	userNotification.title = nsTitle;
	userNotification.informativeText = nsText;
	[[NSUserNotificationCenter defaultUserNotificationCenter] deliverNotification:userNotification];
#pragma clang diagnostic pop
}

// Show banners also while far2m is the active app (Options > Notifications >
// "Only if background" off); without this macOS keeps them silent.
@interface Far2mNotificationDelegate : NSObject <UNUserNotificationCenterDelegate>
@end

@implementation Far2mNotificationDelegate
- (void)userNotificationCenter:(UNUserNotificationCenter *)center
	willPresentNotification:(UNNotification *)notification
	withCompletionHandler:(void (^)(UNNotificationPresentationOptions))completionHandler
{
	completionHandler(UNNotificationPresentationOptionBanner | UNNotificationPresentationOptionSound);
}
@end

bool MacDisplayNotify(const char *title, const char *text)
{
	NSString *nsTitle = [NSString stringWithUTF8String:title];
	NSString *nsText  = [NSString stringWithUTF8String:text];

	if (!NSBundle.mainBundle.bundleIdentifier) {
		LegacyNotify(nsTitle, nsText);
		return true;
	}

	static Far2mNotificationDelegate *s_delegate = nil;
	UNUserNotificationCenter *center = [UNUserNotificationCenter currentNotificationCenter];
	if (!s_delegate) {
		s_delegate = [[Far2mNotificationDelegate alloc] init];
		center.delegate = s_delegate;
	}

	// The first call shows macOS's "Allow notifications" prompt; later ones return at once
	[center requestAuthorizationWithOptions:(UNAuthorizationOptionAlert | UNAuthorizationOptionSound)
		completionHandler:^(BOOL granted, NSError *error) {
		if (!granted) {
			if (error) { // could not ask at all: fall back to the old API
				dispatch_async(dispatch_get_main_queue(), ^{ LegacyNotify(nsTitle, nsText); });
			}
			return; // the user turned far2m's notifications off
		}
		UNMutableNotificationContent *content = FAR2M_AUTORELEASE([[UNMutableNotificationContent alloc] init]);
		content.title = nsTitle;
		content.body = nsText;
		content.sound = [UNNotificationSound defaultSound];
		UNNotificationRequest *request = [UNNotificationRequest
			requestWithIdentifier:[[NSUUID UUID] UUIDString] content:content trigger:nil];
		[center addNotificationRequest:request withCompletionHandler:nil];
	}];
	return true;
}
