/*
This file is part of AuraGram Desktop (fork of Telegram Desktop).
Maintained by @wmashr (https://github.com/wmashr/auragram-desktop).
GNU GPL v2+ license.
*/
#pragma once

#include "base/basic_types.h"
#include "data/data_peer_id.h"

#include <QtCore/QMap>
#include <QtCore/QSet>
#include <QtCore/QString>
#include <QtCore/QStringList>
#include <functional>

class PeerData;
class History;

namespace AuraGram {

enum class AuditOutcome {
	AiSafe24h,
	EduAutoApproved,
	Fallback48h,
	Restricted,
};

struct CooldownInfo {
	qint64 peerId = 0;
	QString title;
	qint64 unlockAt = 0;
	bool isFallback48h = false;
};

struct TrustedGroupInfo {
	qint64 peerId = 0;
	QString title;
	QString reason;
};

struct RestrictedGroupInfo {
	qint64 peerId = 0;
	QString title;
	QString reason;
};

class Engine final {
public:
	static Engine &Instance();

	// Immutable family-safety & zero-clutter guardrails
	[[nodiscard]] bool blockGlobalSearch() const { return true; }
	[[nodiscard]] bool blockStories() const { return true; }
	[[nodiscard]] bool blockSimilarChannels() const { return true; }
	[[nodiscard]] bool hideProxySponsor() const { return true; }
	[[nodiscard]] bool lockSensitiveContentFilter() const { return true; }

	// Toggleable privacy, comfort & folder preferences
	[[nodiscard]] bool hideSponsoredMessages() const;
	void setHideSponsoredMessages(bool value);

	[[nodiscard]] bool hidePremiumUpsells() const;
	void setHidePremiumUpsells(bool value);

	[[nodiscard]] bool hidePhoneNumber() const;
	void setHidePhoneNumber(bool value);

	[[nodiscard]] bool hideTypingStatus() const;
	void setHideTypingStatus(bool value);

	[[nodiscard]] bool hideAllChatsTab() const;
	void setHideAllChatsTab(bool value);

	[[nodiscard]] bool folderIconsOnly() const;
	void setFolderIconsOnly(bool value);

	[[nodiscard]] bool unlimitedPins() const;
	void setUnlimitedPins(bool value);

	// BYO Gemini API key (stored locally only, never hardcoded)
	[[nodiscard]] QString geminiApiKey() const;
	void setGeminiApiKey(const QString &key);
	[[nodiscard]] bool hasGeminiApiKey() const;

	// Hidden Chat Vault + WhatsApp-style Secret Code (SHA-256)
	[[nodiscard]] bool isVaulted(PeerId peerId) const;
	void setVaulted(PeerId peerId, const QString &title, bool vaulted);
	[[nodiscard]] QMap<qint64, QString> vaultedChats() const;

	[[nodiscard]] bool hasVaultSecretCode() const;
	void setVaultSecretCode(const QString &rawCode);
	void clearVaultSecretCode();
	[[nodiscard]] bool matchesVaultSecretCode(const QString &input) const;

	// Quota-smart group/channel media shield (1-on-1 DMs & avatars always normal)
	[[nodiscard]] bool shouldPauseMedia(not_null<PeerData*> peer) const;
	[[nodiscard]] bool isPeerTrusted(PeerId peerId) const;
	[[nodiscard]] bool isPeerRestricted(PeerId peerId) const;
	[[nodiscard]] qint64 remainingCooldownSeconds(PeerId peerId) const;
	[[nodiscard]] bool isFallback48hCooldown(PeerId peerId) const;

	[[nodiscard]] QList<CooldownInfo> pendingCooldowns() const;
	[[nodiscard]] QList<TrustedGroupInfo> trustedGroups() const;
	[[nodiscard]] QList<RestrictedGroupInfo> restrictedGroups() const;

	void revokeTrust(qint64 peerId);
	void clearRestricted(qint64 peerId);

	// Keyword filters (explicit restricted filter + 35,234-keyword offline STEM matcher)
	[[nodiscard]] bool containsRestrictedKeyword(const QString &text) const;
	[[nodiscard]] bool matchesEducationCommunity(
		const QString &title,
		const QString &username,
		const QStringList &sampleMessages) const;
	[[nodiscard]] int educationKeywordCount() const;

	// 1-call Gemini AI audit of latest 10 messages when requesting Trust
	void runGroupTrustAudit(
		not_null<PeerData*> peer,
		History *history,
		std::function<void(AuditOutcome, QString)> callback);

	// On-tap Gemini AI message translation (BYO Gemini key)
	void translateTextWithGemini(
		const QString &sourceText,
		const QString &targetLanguage,
		std::function<void(bool, QString)> callback);

	// Helper: format remaining seconds into human-readable string
	[[nodiscard]] static QString FormatDuration(qint64 seconds);

private:
	Engine();

	void load();
	void save() const;
	void loadEducationKeywords();
	[[nodiscard]] QString configFilePath() const;
	[[nodiscard]] static QString HashSecretCode(const QString &raw);
	[[nodiscard]] static qint64 PeerKey(PeerId peerId);

	void finalizeAiFallback(
		qint64 peerKey,
		const QString &title,
		const QString &username,
		const QStringList &messages,
		const QString &aiError,
		std::function<void(AuditOutcome, QString)> callback);

	bool _hideSponsoredMessages = true;
	bool _hidePremiumUpsells = true;
	bool _hidePhoneNumber = true;
	bool _hideTypingStatus = false;
	bool _hideAllChatsTab = false;
	bool _folderIconsOnly = false;
	bool _unlimitedPins = true;

	QString _geminiApiKey;
	QString _vaultSecretCodeHash;

	QMap<qint64, QString> _vaultedChats;
	QMap<qint64, TrustedGroupInfo> _trustedGroups;
	QMap<qint64, CooldownInfo> _cooldowns;
	QMap<qint64, RestrictedGroupInfo> _restrictedGroups;

	QSet<QString> _eduKeywords;
	bool _eduLoaded = false;
};

} // namespace AuraGram
