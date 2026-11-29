#pragma once

// OBS layer: a clone canvas — the engine behind view::CanvasCloneDock. It makes the canvas, mirrors another canvas
// into it every frame (duplicating scenes and items as they change) with up to five sources replaced, keeps the
// list of sources a replacement can name, and draws the canvas for the dock's preview. Free of obs.h.

#include "../model/canvas.hpp"

#include <QObject>
#include <QPair>
#include <QString>
#include <QVector>

#include <memory>

struct obs_canvas;
struct obs_data;
struct obs_display;

namespace fiji::obs {

class CanvasClone : public QObject {
	Q_OBJECT

public:
	struct SourceChoice {
		QString name;
		QString uuid;
	};
	static constexpr int Replacements = 5;

	// Takes the reference to `settings` (the clone's entry in the profile).
	explicit CanvasClone(obs_data *settings, QObject *parent = nullptr);
	~CanvasClone() override;

	static QVector<CanvasClone *> all();

	obs_canvas *canvas() const;
	QString uuid() const;
	uint32_t width() const;
	uint32_t height() const;
	long long color() const;
	void updateSettings(obs_data *settings); // new settings (may be null: re-read)

	QVector<SourceChoice> sourceChoices() const; // sorted by name
	QVector<QPair<QString, QString>> replacements() const; // (source, replacement) names, Replacements entries
	void setReplacement(int index, bool replacement, const QString &name);

	QString storedString(const QString &key) const;
	bool storedBool(const QString &key, bool fallback) const;
	void setStoredString(const QString &key, const QString &value);
	void setStoredBool(const QString &key, bool value);
	QVector<model::SavedProjector> savedProjectors() const;
	void setSavedProjectors(const QVector<model::SavedProjector> &projectors);
	void screenshot();

	void attachPreview(obs_display *display);
	void detachPreview(obs_display *display);

	struct Impl;

signals:
	void sourceAdded(const QString &name, const QString &uuid);
	void sourceRemoved(const QString &name);
	void replacementsChanged();

private:
	std::unique_ptr<Impl> d;
};

} // namespace fiji::obs
