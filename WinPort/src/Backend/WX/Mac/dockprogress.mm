// macOS: progress of far's long operations (copy, move, delete) as a bar on
// the Dock icon, like Finder and Safari downloads show it.
// far puts the percentage in front of the window title as "{NN%} ...";
// WinPortPanel::OnTitleChangedSync passes every new title here.
#import <Cocoa/Cocoa.h>
#include <wchar.h>
#include "dockprogress.h"

@interface Far2mDockProgressView : NSView
@property (nonatomic) double fraction;
@end

@implementation Far2mDockProgressView
- (void)drawRect:(NSRect)dirtyRect
{
	const NSRect b = self.bounds;
	[[NSApp applicationIconImage] drawInRect:b];

	const CGFloat h = round(b.size.height * 0.12);
	NSRect track = NSMakeRect(b.origin.x + b.size.width * 0.1, b.origin.y + b.size.height * 0.08,
		b.size.width * 0.8, h);
	const CGFloat r = h / 2;

	[[NSColor colorWithCalibratedWhite:0.15 alpha:0.85] setFill];
	[[NSBezierPath bezierPathWithRoundedRect:track xRadius:r yRadius:r] fill];

	NSRect fill = NSInsetRect(track, 2, 2);
	fill.size.width = MAX(fill.size.height, fill.size.width * self.fraction);
	const CGFloat fr = fill.size.height / 2;
	[[NSColor controlAccentColor] setFill];
	[[NSBezierPath bezierPathWithRoundedRect:fill xRadius:fr yRadius:fr] fill];
}
@end

static Far2mDockProgressView *s_view = nil;
static int s_percent = -1;

static void SetDockProgress(int percent)
{
	if (percent == s_percent) {
		return;
	}
	s_percent = percent;
	NSDockTile *tile = NSApp.dockTile;
	if (percent < 0) {
		tile.contentView = nil;
#if !__has_feature(objc_arc)
		[s_view release];
#endif
		s_view = nil;
	} else {
		if (!s_view) {
			const NSSize size = tile.size;
			s_view = [[Far2mDockProgressView alloc] initWithFrame:NSMakeRect(0, 0, size.width, size.height)];
			tile.contentView = s_view;
		}
		s_view.fraction = percent / 100.0;
	}
	[tile display];
}

// Main thread. "{NN%} text" shows NN% on the Dock icon, any other title hides it.
void MacDockProgressFromTitle(const wchar_t *title)
{
	int percent = -1;
	if (title && title[0] == L'{') {
		int v = 0, digits = 0;
		const wchar_t *p = title + 1;
		for (; *p >= L'0' && *p <= L'9' && digits < 3; ++p, ++digits) {
			v = v * 10 + (*p - L'0');
		}
		if (digits > 0 && p[0] == L'%' && p[1] == L'}' && v <= 100) {
			percent = v;
		}
	}
	@autoreleasepool {
		SetDockProgress(percent);
	}
}
