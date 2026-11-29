#pragma once

// OBS adapter: the plugin's outputs as the profile lists them ("outputs"), kept as obs::OutputEntry objects in the
// profile's order, and which of OBS's own outputs the dock shows ("main_*_output_show"). Free of obs.h.

#include "../model/output-info.hpp"

#include <QJsonArray>
#include <QStringList>
#include <QObject>
#include <QString>
#include <vector>

namespace fiji::obs {

class OutputEntry;

class OutputCatalog : public QObject {
	Q_OBJECT

public:
	explicit OutputCatalog(QObject *parent = nullptr);
	~OutputCatalog() override;

	void load(); // from the profile: new outputs are made, changed ones updated, gone ones removed
	void saveHotkeys();
	void clear();

	const std::vector<OutputEntry *> &entries() const { return entries_; }
	OutputEntry *find(const QString &name) const;
	model::MainShown mainShown() const { return shown_; }
	QJsonArray outputsJson() const; // the get_outputs request's list

signals:
	void changed(); // the list or its order changed: show it again

private:
	std::vector<OutputEntry *> entries_;
	model::MainShown shown_;
};

// The Outputs dock's own hotkeys: start/stop all, start all streams, start all recordings, and one start/stop pair
// per output group. Saved in the profile.
class OutputHotkeys : public QObject {
	Q_OBJECT

public:
	explicit OutputHotkeys(QObject *parent = nullptr);
	~OutputHotkeys() override;

	void load();
	void save();
	void setGroups(const QStringList &groups); // (re)registers the group pairs, keeping their keys

signals:
	void startAll(bool streamOnly, bool recordOnly);
	void stopAll(bool streamOnly, bool recordOnly);
	void startGroup(const QString &group);
	void stopGroup(const QString &group);

private:
	struct Group;
	void saveGroups();
	void clearGroups();

	size_t startStop_, startStreams_, startRecordings_;
	std::vector<Group *> groups_;
};

} // namespace fiji::obs
