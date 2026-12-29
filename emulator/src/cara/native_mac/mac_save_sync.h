// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
namespace Cara::MacUI {
void StartLibrarySaveSync();
void StopLibrarySaveSync();
void ShowSaveSync();
bool PrepareSaveSync(bool& enabled);
bool CaptureSaveSync();
void FinishSaveSync();
}
