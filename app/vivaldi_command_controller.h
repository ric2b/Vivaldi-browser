// Copyright (c) 2016 Vivaldi Technologies AS. All rights reserved

#ifndef APP_VIVALDI_COMMAND_CONTROLLER_H_
#define APP_VIVALDI_COMMAND_CONTROLLER_H_

class CommandUpdater;
class BrowserWindowInterface;

namespace vivaldi {
enum VivaldiScrollType {
  kVivaldiNoScrollType = 0,
  kVivaldiScrollWheel,
  kVivaldiScrollTrackpad,
  kVivaldiScrollInertial
};

bool GetIsEnabledWithNoWindows(int action, bool* enabled);
bool GetIsEnabled(int action, bool hasWindow, bool* enabled);
bool GetIsSupportedInSettings(int action);
void SetVivaldiScrollType(int scrollType);
void UpdateCommandsForVivaldi(CommandUpdater*);
bool ExecuteVivaldiCommands(BrowserWindowInterface* browser, int id);
}  // namespace vivaldi

#endif  // APP_VIVALDI_COMMAND_CONTROLLER_H_
