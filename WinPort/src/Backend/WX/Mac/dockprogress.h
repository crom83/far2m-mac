#pragma once

// Main thread: a window title starting with "{NN%}" (far's copy/move/delete
// progress) shows a progress bar on the Dock icon, any other title hides it.
void MacDockProgressFromTitle(const wchar_t *title);
