// far2m_quicklook - tiny helper that shows macOS Quick Look panel for far2m.
//
// Protocol: far2m writes absolute file paths to helper's stdin, one per line.
//  - non-empty line: show Quick Look panel (if hidden) and preview that file
//  - EOF (far2m closed pipe or exited): close panel and exit
// When user closes the panel by its own close button, the helper exits too,
// so far2m notices that on next write attempt (EPIPE) and treats Quick Look as closed.

#import <Cocoa/Cocoa.h>
#import <Quartz/Quartz.h>

@interface QLHelper : NSObject <NSApplicationDelegate, QLPreviewPanelDataSource, QLPreviewPanelDelegate>
@property (strong) NSURL *currentURL;
@property BOOL controlling;
@end

@implementation QLHelper

- (void)applicationDidFinishLaunching:(NSNotification *)notification
{
	[[NSNotificationCenter defaultCenter] addObserver:self
		selector:@selector(panelWillClose:)
		name:NSWindowWillCloseNotification
		object:nil];

	[NSThread detachNewThreadSelector:@selector(readInput) toTarget:self withObject:nil];
}

- (void)readInput
{
	char buf[0x10000];
	while (fgets(buf, sizeof(buf), stdin)) {
		size_t len = strlen(buf);
		while (len && (buf[len - 1] == '\n' || buf[len - 1] == '\r'))
			buf[--len] = 0;
		if (!len)
			continue;
		NSString *path = [NSString stringWithUTF8String:buf];
		if (!path)
			continue;
		dispatch_async(dispatch_get_main_queue(), ^{
			[self showPath:path];
		});
	}
	dispatch_async(dispatch_get_main_queue(), ^{
		[NSApp terminate:nil];
	});
}

- (void)showPath:(NSString *)path
{
	self.currentURL = [NSURL fileURLWithPath:path];
	QLPreviewPanel *panel = [QLPreviewPanel sharedPreviewPanel];
	if (!self.controlling) {
		// Make sure panel asks us (app delegate is in responder chain) for data
		[panel updateController];
	}
	if (self.controlling) {
		[panel reloadData];
		[panel refreshCurrentPreviewItem];
	} else {
		panel.dataSource = self;
		panel.delegate = self;
		[panel reloadData];
	}
	if (![panel isVisible]) {
		// Show panel without activating helper, so terminal keeps keyboard focus
		[panel orderFrontRegardless];
	}
}

- (void)panelWillClose:(NSNotification *)notification
{
	if (notification.object == [QLPreviewPanel sharedPreviewPanel]) {
		exit(0);
	}
}

// QLPreviewPanelController (informal protocol, looked up via responder chain)
- (BOOL)acceptsPreviewPanelControl:(QLPreviewPanel *)panel
{
	return YES;
}

- (void)beginPreviewPanelControl:(QLPreviewPanel *)panel
{
	self.controlling = YES;
	panel.dataSource = self;
	panel.delegate = self;
}

- (void)endPreviewPanelControl:(QLPreviewPanel *)panel
{
	self.controlling = NO;
}

// QLPreviewPanelDataSource
- (NSInteger)numberOfPreviewItemsInPreviewPanel:(QLPreviewPanel *)panel
{
	return self.currentURL ? 1 : 0;
}

- (id<QLPreviewItem>)previewPanel:(QLPreviewPanel *)panel previewItemAtIndex:(NSInteger)index
{
	return self.currentURL;
}

@end

int main(int argc, const char *argv[])
{
	@autoreleasepool {
		NSApplication *app = [NSApplication sharedApplication];
		[app setActivationPolicy:NSApplicationActivationPolicyAccessory];
		QLHelper *helper = [[QLHelper alloc] init];
		app.delegate = helper;
		[app run];
	}
	return 0;
}
