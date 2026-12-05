// far3compat: <initguid.h> makes DEFINE_GUID define the GUIDs. Windows marks
// them selectany; here each source file gets its own static copy.
#pragma once
#undef DEFINE_GUID
#define DEFINE_GUID(name, l, w1, w2, b1, b2, b3, b4, b5, b6, b7, b8) \
	static const GUID name = { l, w1, w2, { b1, b2, b3, b4, b5, b6, b7, b8 } }
