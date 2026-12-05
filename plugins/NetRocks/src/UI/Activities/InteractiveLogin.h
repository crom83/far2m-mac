#pragma once

// save: if not null, the dialog has a 'save password' checkbox, in/out
bool InteractiveLogin(const std::string &display_name, unsigned int retry, std::string &username, std::string &password, bool *save = nullptr);
