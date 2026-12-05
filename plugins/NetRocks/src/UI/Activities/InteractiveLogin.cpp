#include <utils.h>
#include <string>
#include <windows.h>
#include "../DialogUtils.h"
#include "../../lng.h"
#include "../../PooledStrings.h"

/*
345                                            50
 ============== Login credentials =============
| Connecting to :     [TEXTBOX               ] |
| YUsername:          [EDITBOX               ] |
| UPassword:          [EDITBOX               ] |
|----------------------------------------------|
|   [       Ok      ]      [    Cancel    ]    |
 ==============================================
    6                     29       38
*/

class InteractiveLoginDialog : BaseDialog
{
	int _i_dblbox, _i_username, _i_password, _i_connect, _i_save = -1;
public:
	InteractiveLoginDialog(const std::string &display_name, unsigned int retry, bool with_save)
	{
		_i_dblbox = _di.SetBoxTitleItem(retry ? MLoginAuthRetryTitle : MLoginAuthTitle);
		_di.SetLine(2);
		_di.AddAtLine(DI_TEXT, 5,24, 0, retry ? MLoginAuthRetryTo : MLoginAuthTo);
		_di.AddAtLine(DI_TEXT, 25,48, 0, display_name.c_str());

		_di.NextLine();
		_di.AddAtLine(DI_TEXT, 5,24, 0, MUserName);
		_i_username = _di.AddAtLine(DI_EDIT, 28,48, DIF_HISTORY, "", "NetRocks_History_User");

		_di.NextLine();
		_di.AddAtLine(DI_TEXT, 5,24, 0, MPassword);
		_i_password = _di.AddAtLine(DI_PSWEDIT, 28,48, 0, "");

		if (with_save) {
			_di.NextLine();
			_i_save = _di.AddAtLine(DI_CHECKBOX, 5,48, 0, MLoginSaveToKeychain);
		}

		_di.NextLine();
		_di.AddAtLine(DI_TEXT, 4,49, DIF_BOXCOLOR | DIF_SEPARATOR);

		_di.NextLine();
		_i_connect = _di.AddAtLine(DI_BUTTON, 6,23, DIF_CENTERGROUP, MConnect);
		_di.AddAtLine(DI_BUTTON, 30,45, DIF_CENTERGROUP, MCancel);

		if (retry) {
			std::string title;
			TextFromDialogControl(_i_dblbox, title);
			title+= StrPrintf(" (%u)", retry);
			TextToDialogControl(_i_dblbox, title);
		}

		SetFocusedDialogControl(_i_username);
		SetDefaultDialogControl(_i_connect);
	}

	bool Ask(std::string &username, std::string &password, bool *save)
	{
		if (_i_save != -1)
			SetCheckedDialogControl(_i_save, *save);
		TextToDialogControl(_i_username, username);
		TextToDialogControl(_i_password, password);

		SetFocusedDialogControl((username.empty() || !password.empty()) ? _i_username : _i_password);

		if (Show(L"InteractiveLoginDialog", 6, 2) != _i_connect)
			return false;

		TextFromDialogControl(_i_username, username);
		TextFromDialogControl(_i_password, password);
		if (_i_save != -1)
			*save = IsCheckedDialogControl(_i_save);
		//fprintf(stderr, "username='%s', password='%s'\n", username.c_str(), password.c_str());
		return true;
	}
};

bool InteractiveLogin(const std::string &display_name, unsigned int retry, std::string &username, std::string &password, bool *save)
{
	return InteractiveLoginDialog(display_name, retry, save != nullptr).Ask(username, password, save);
}
