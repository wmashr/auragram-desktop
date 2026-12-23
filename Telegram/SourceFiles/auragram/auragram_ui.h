/*
This file is part of AuraGram Desktop (fork of Telegram Desktop).
Maintained by @wmashr (https://github.com/wmashr/auragram-desktop).
GNU GPL v2+ license.
*/
#pragma once

#include "base/basic_types.h"

#include <QtCore/QString>

class PeerData;

namespace Window {
class SessionController;
} // namespace Window

namespace AuraGram {

void ShowShieldSettingsBox(not_null<Window::SessionController*> controller);
void ShowVaultBox(not_null<Window::SessionController*> controller);
void ShowGroupTrustBox(
	not_null<Window::SessionController*> controller,
	not_null<PeerData*> peer);
void ShowAiTranslateBox(
	not_null<Window::SessionController*> controller,
	const QString &sourceText);

} // namespace AuraGram
