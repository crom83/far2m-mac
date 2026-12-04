#pragma once
#include <wx/wx.h>
#include "wx/taskbar.h"

class MacDockIcon : public wxTaskBarIcon
{
public:
	MacDockIcon();

	virtual wxMenu *CreatePopupMenu();

	wxDECLARE_EVENT_TABLE();
	void OnMenuNewInstance(wxCommandEvent& );
};

// Starts another far2mac window (process): the Dock menu's "New instance" and Cmd+N
void MacStartNewInstance();
