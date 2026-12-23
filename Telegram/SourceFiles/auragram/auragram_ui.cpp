/*
This file is part of AuraGram Desktop (fork of Telegram Desktop).
Maintained by @wmashr (https://github.com/wmashr/auragram-desktop).
GNU GPL v2+ license.
*/
#include "auragram/auragram_ui.h"

#include "auragram/auragram_engine.h"
#include "base/weak_ptr.h"
#include "core/file_utilities.h"
#include "data/data_peer.h"
#include "data/data_session.h"
#include "history/history.h"
#include "lang/lang_keys.h"
#include "main/main_session.h"
#include "ui/boxes/confirm_box.h"
#include "ui/layers/generic_box.h"
#include "ui/text/text_utilities.h"
#include "ui/toast/toast.h"
#include "ui/vertical_list.h"
#include "ui/widgets/buttons.h"
#include "ui/widgets/fields/input_field.h"
#include "ui/widgets/labels.h"
#include "ui/wrap/vertical_layout.h"
#include "window/window_session_controller.h"

#include "styles/style_boxes.h"
#include "styles/style_layers.h"
#include "styles/style_settings.h"

#include <QtGui/QClipboard>
#include <QtGui/QGuiApplication>

namespace AuraGram {
namespace {

void ShowGeminiKeyDialog(not_null<Window::SessionController*> controller) {
	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(rpl::single(u"Gemini AI API Key (BYO)"_q));
		auto *layout = box->verticalLayout();
		layout->add(
			object_ptr<Ui::FlatLabel>(
				box,
				u"Enter your personal Google AI Studio Gemini API key to enable 1-call group safety audits and AI message translation. Stored locally only."_q,
				st::boxLabel),
			st::boxRowPadding);
		Ui::AddSkip(layout);
		const auto field = layout->add(
			object_ptr<Ui::InputField>(
				box,
				st::defaultInputField,
				rpl::single(u"Paste Gemini API key (leave empty to clear)"_q),
				Engine::Instance().geminiApiKey()),
			st::boxRowPadding);
		box->setFocusCallback([=] { field->setFocusFast(); });
		box->addButton(tr::lng_settings_save(), [=] {
			Engine::Instance().setGeminiApiKey(field->getLastText());
			box->closeBox();
			controller->uiShow()->showToast(
				Engine::Instance().hasGeminiApiKey()
					? u"Gemini AI API key saved locally."_q
					: u"Gemini AI API key cleared."_q);
		});
		box->addButton(tr::lng_cancel(), [=] { box->closeBox(); });
	}));
}

void ShowSecretCodeDialog(not_null<Window::SessionController*> controller) {
	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(rpl::single(u"Hidden Vault Secret Code"_q));
		auto *layout = box->verticalLayout();
		layout->add(
			object_ptr<Ui::FlatLabel>(
				box,
				u"Set a WhatsApp-style Secret Code. Once active, vaulted chats disappear completely from Settings — type your Secret Code into the main Search Bar to unlock your Hidden Vault."_q,
				st::boxLabel),
			st::boxRowPadding);
		Ui::AddSkip(layout);
		const auto field = layout->add(
			object_ptr<Ui::InputField>(
				box,
				st::defaultInputField,
				rpl::single(u"Secret code (min 3 chars)"_q),
				QString()),
			st::boxRowPadding);
		box->setFocusCallback([=] { field->setFocusFast(); });
		box->addButton(tr::lng_settings_save(), [=] {
			const auto code = field->getLastText().trimmed();
			if (code.size() < 3) {
				controller->uiShow()->showToast(u"Secret code must be at least 3 characters."_q);
				return;
			}
			Engine::Instance().setVaultSecretCode(code);
			box->closeBox();
			controller->uiShow()->showToast(
				u"Vault Secret Code active! Type it in Search to unlock Hidden Vault."_q);
		});
		if (Engine::Instance().hasVaultSecretCode()) {
			box->addLeftButton(rpl::single(u"Remove Code"_q), [=] {
				Engine::Instance().clearVaultSecretCode();
				box->closeBox();
				controller->uiShow()->showToast(u"Vault Secret Code removed."_q);
			});
		}
		box->addButton(tr::lng_cancel(), [=] { box->closeBox(); });
	}));
}

} // namespace

void ShowVaultBox(not_null<Window::SessionController*> controller) {
	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(rpl::single(u"AuraGram Secret Vault"_q));
		auto *layout = box->verticalLayout();
		const auto vaulted = Engine::Instance().vaultedChats();
		if (vaulted.isEmpty()) {
			layout->add(
				object_ptr<Ui::FlatLabel>(
					box,
					u"Your Secret Vault is empty. Right-click any chat in the chat list and select \"Move to Hidden Vault\"."_q,
					st::boxLabel),
				st::boxRowPadding);
		} else {
			layout->add(
				object_ptr<Ui::FlatLabel>(
					box,
					u"Click any chat to open it, or remove it from the Hidden Vault."_q,
					st::boxLabel),
				st::boxRowPadding);
			Ui::AddSkip(layout);
			for (auto it = vaulted.cbegin(); it != vaulted.cend(); ++it) {
				const auto rawId = it.key();
				const auto title = it.value();
				const auto btn = layout->add(object_ptr<Ui::SettingsButton>(
					box,
					rpl::single(title + u"  (Open)"_q),
					st::settingsButtonNoIcon));
				btn->setClickedCallback([=] {
					const auto peer = controller->session().data().peer(
						PeerId(static_cast<uint64>(rawId)));
					box->closeBox();
					controller->showPeerHistory(peer);
				});
				const auto unhide = layout->add(object_ptr<Ui::SettingsButton>(
					box,
					rpl::single(u"   Unhide: "_q + title),
					st::settingsButtonNoIcon));
				unhide->setClickedCallback([=] {
					Engine::Instance().setVaulted(
						PeerId(static_cast<uint64>(rawId)),
						title,
						false);
					box->closeBox();
					controller->uiShow()->showToast(u"Removed from Hidden Vault."_q);
				});
			}
		}
		box->addButton(tr::lng_close(), [=] { box->closeBox(); });
	}));
}

void ShowGroupTrustBox(
		not_null<Window::SessionController*> controller,
		not_null<PeerData*> peer) {
	const auto &engine = Engine::Instance();
	const auto peerId = peer->id;
	const auto title = peer->name();
	const auto remaining = engine.remainingCooldownSeconds(peerId);
	const auto restricted = engine.isPeerRestricted(peerId);
	const auto trusted = engine.isPeerTrusted(peerId);

	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(rpl::single(u"AuraGram Family-Safe Media Shield"_q));
		auto *layout = box->verticalLayout();

		if (trusted) {
			layout->add(
				object_ptr<Ui::FlatLabel>(
					box,
					u"\"%1\" is already verified & trusted. Media displays normally."_q.arg(title),
					st::boxLabel),
				st::boxRowPadding);
			box->addButton(rpl::single(u"Revoke Trust"_q), [=] {
				Engine::Instance().revokeTrust(static_cast<qint64>(peerId.value));
				box->closeBox();
				controller->uiShow()->showToast(u"Trust revoked. Media paused for this community."_q);
			});
			box->addButton(tr::lng_close(), [=] { box->closeBox(); });
			return;
		}

		if (remaining > 0) {
			const auto mode = Engine::Instance().isFallback48hCooldown(peerId)
				? u"48h offline safety fallback"_q
				: u"24h AI-verified cooldown"_q;
			layout->add(
				object_ptr<Ui::FlatLabel>(
					box,
					u"\"%1\" is in %2.\n\nTime remaining until media unlocks: %3"_q
						.arg(title)
						.arg(mode)
						.arg(Engine::FormatDuration(remaining)),
					st::boxLabel),
				st::boxRowPadding);
			box->addButton(tr::lng_close(), [=] { box->closeBox(); });
			return;
		}

		const auto intro = restricted
			? u"\"%1\" was previously marked restricted. You can run a fresh 1-call Gemini AI audit of its latest 10 messages (or offline STEM keyword verification if AI is unavailable)."_q.arg(title)
			: u"Media in unverified public groups and channels is paused to keep AuraGram calm and family-safe (0 Gemini API calls while scrolling).\n\nClick \"Trust Group (24h)\" to run 1 Gemini AI audit of the latest 10 messages, then start a 24h trust cooldown. If AI is offline, verified STEM / Revision study groups auto-approve immediately and other clean communities unlock after 48h."_q;
		layout->add(
			object_ptr<Ui::FlatLabel>(box, intro, st::boxLabel),
			st::boxRowPadding);

		box->addButton(rpl::single(u"Trust Group (24h)"_q), [=, weak = base::make_weak(controller)] {
			box->closeBox();
			if (!weak) {
				return;
			}
			weak->uiShow()->showToast(u"Running AuraGram AI safety audit on latest 10 messages..."_q);
			const auto history = weak->session().data().historyLoaded(peer);
			Engine::Instance().runGroupTrustAudit(
				peer,
				history,
				[=](AuditOutcome outcome, QString message) {
					if (!weak) {
						return;
					}
					weak->show(Ui::MakeInformBox(message));
					if (outcome == AuditOutcome::EduAutoApproved) {
						weak->uiShow()->showToast(u"Study community auto-approved! Re-open chat to view media."_q);
					}
				});
		});
		box->addButton(tr::lng_cancel(), [=] { box->closeBox(); });
	}));
}

void ShowAiTranslateBox(
		not_null<Window::SessionController*> controller,
		const QString &sourceText) {
	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(rpl::single(u"AuraGram AI Translate (Gemini)"_q));
		auto *layout = box->verticalLayout();
		const auto status = layout->add(
			object_ptr<Ui::FlatLabel>(
				box,
				u"Translating with Gemini 2.5 Flash-Lite..."_q,
				st::boxLabel),
			st::boxRowPadding);
		status->setSelectable(true);

		const auto translated = std::make_shared<QString>();
		const auto weakLabel = base::make_weak(status);
		Engine::Instance().translateTextWithGemini(
			sourceText,
			u"English"_q,
			[=](bool ok, QString result) {
				if (ok) {
					*translated = result;
				}
				if (!weakLabel) {
					return;
				}
				weakLabel->setText(ok ? result : (u"Error: "_q + result));
			});

		box->addLeftButton(rpl::single(u"Copy"_q), [=] {
			if (!translated->isEmpty()) {
				QGuiApplication::clipboard()->setText(*translated);
				controller->uiShow()->showToast(u"Copied translation to clipboard."_q);
			}
		});
		box->addButton(tr::lng_close(), [=] { box->closeBox(); });
	}));
}

void ShowShieldSettingsBox(not_null<Window::SessionController*> controller) {
	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(rpl::single(u"AuraGram Shield"_q));
		auto *layout = box->verticalLayout();
		auto &engine = Engine::Instance();

		Ui::AddSubsectionTitle(layout, rpl::single(u"Core Family-Safe Guardrails (Always On)"_q));
		layout->add(
			object_ptr<Ui::FlatLabel>(
				box,
				u"• Global public search & public posts blocked\n"
				u"• Stories, Similar Channels & Proxy Sponsors hidden\n"
				u"• Sensitive content filter locked ON\n"
				u"• Unverified group media paused (1-on-1 DMs & avatars normal)\n"
				u"• Offline STEM fallback active (%1 keywords loaded)"_q
					.arg(engine.educationKeywordCount()),
				st::boxLabel),
			st::boxRowPadding);

		Ui::AddSkip(layout);
		Ui::AddDivider(layout);
		Ui::AddSkip(layout);
		Ui::AddSubsectionTitle(layout, rpl::single(u"Privacy, Focus & Extended Tabs"_q));

		const auto addToggle = [&](const QString &label, bool initial, auto setter) {
			layout->add(object_ptr<Ui::SettingsButton>(
				box,
				rpl::single(label),
				st::settingsButtonNoIcon)
			)->toggleOn(
				rpl::single(initial)
			)->toggledChanges(
			) | rpl::on_next([=](bool value) {
				setter(value);
			}, box->lifetime());
		};

		addToggle(u"Hide Sponsored Channel Ads"_q, engine.hideSponsoredMessages(), [](bool v) {
			Engine::Instance().setHideSponsoredMessages(v);
		});
		addToggle(u"Hide Premium / Stars / Gift Upsells"_q, engine.hidePremiumUpsells(), [](bool v) {
			Engine::Instance().setHidePremiumUpsells(v);
		});
		addToggle(u"Hide Phone Number in Settings"_q, engine.hidePhoneNumber(), [](bool v) {
			Engine::Instance().setHidePhoneNumber(v);
		});
		addToggle(u"Hide Typing & Recording Status"_q, engine.hideTypingStatus(), [](bool v) {
			Engine::Instance().setHideTypingStatus(v);
		});
		addToggle(u"Hide \"All Chats\" Folder Tab"_q, engine.hideAllChatsTab(), [](bool v) {
			Engine::Instance().setHideAllChatsTab(v);
		});
		addToggle(u"Folder Icons Only (Compact Sidebar)"_q, engine.folderIconsOnly(), [](bool v) {
			Engine::Instance().setFolderIconsOnly(v);
		});
		addToggle(u"Unlimited Local Pinned Chats"_q, engine.unlimitedPins(), [](bool v) {
			Engine::Instance().setUnlimitedPins(v);
		});

		Ui::AddSkip(layout);
		Ui::AddDivider(layout);
		Ui::AddSkip(layout);
		Ui::AddSubsectionTitle(layout, rpl::single(u"Gemini AI & Secret Vault"_q));

		const auto geminiBtn = layout->add(object_ptr<Ui::SettingsButton>(
			box,
			rpl::single(engine.hasGeminiApiKey()
				? u"Gemini AI API Key (Configured)"_q
				: u"Set Gemini AI API Key (BYO Free Key)"_q),
			st::settingsButtonNoIcon));
		geminiBtn->setClickedCallback([=] {
			ShowGeminiKeyDialog(controller);
		});

		const auto secretBtn = layout->add(object_ptr<Ui::SettingsButton>(
			box,
			rpl::single(engine.hasVaultSecretCode()
				? u"Vault Secret Code (Active — Unlock via Search)"_q
				: u"Set WhatsApp-Style Vault Secret Code"_q),
			st::settingsButtonNoIcon));
		secretBtn->setClickedCallback([=] {
			ShowSecretCodeDialog(controller);
		});

		if (!engine.hasVaultSecretCode()) {
			const auto vaultBtn = layout->add(object_ptr<Ui::SettingsButton>(
				box,
				rpl::single(u"Open Hidden Chat Vault (%1 chats)"_q
					.arg(engine.vaultedChats().size())),
				st::settingsButtonNoIcon));
			vaultBtn->setClickedCallback([=] {
				ShowVaultBox(controller);
			});
		}

		Ui::AddSkip(layout);
		Ui::AddDivider(layout);
		Ui::AddSkip(layout);
		Ui::AddSubsectionTitle(layout, rpl::single(u"Trusted, Cooldown & Restricted Communities"_q));

		const auto pending = engine.pendingCooldowns();
		const auto trusted = engine.trustedGroups();
		const auto restricted = engine.restrictedGroups();
		layout->add(
			object_ptr<Ui::FlatLabel>(
				box,
				u"Pending Cooldowns: %1  •  Trusted: %2  •  Restricted: %3"_q
					.arg(pending.size())
					.arg(trusted.size())
					.arg(restricted.size()),
				st::boxLabel),
			st::boxRowPadding);

		for (const auto &r : restricted) {
			const auto btn = layout->add(object_ptr<Ui::SettingsButton>(
				box,
				rpl::single(u"Clear Restricted Lock: "_q + r.title),
				st::settingsButtonNoIcon));
			btn->setClickedCallback([=] {
				Engine::Instance().clearRestricted(r.peerId);
				controller->uiShow()->showToast(u"Cleared restricted status for "_q + r.title);
				box->closeBox();
			});
		}

		Ui::AddSkip(layout);
		Ui::AddDivider(layout);
		Ui::AddSkip(layout);
		const auto credits = layout->add(object_ptr<Ui::SettingsButton>(
			box,
			rpl::single(u"Maintained by @wmashr — GitHub & Website"_q),
			st::settingsButtonNoIcon));
		credits->setClickedCallback([] {
			File::OpenUrl(u"https://wmashr.github.io/auragram/"_q);
		});

		box->addButton(tr::lng_close(), [=] { box->closeBox(); });
		box->setWidth(st::boxWideWidth);
	}));
}

} // namespace AuraGram
