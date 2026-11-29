#pragma once

// CONTROLLER layer: what view::CanvasCloneDock asks of its clone canvas (obs::CanvasClone).

#include "../model/canvas.hpp"

#include <QObject>
#include <QPair>
#include <QVector>

struct obs_canvas;
struct obs_data;

namespace fiji::obs {
class CanvasClone;
}

namespace fiji::controller {

class CloneController : public QObject {
	Q_OBJECT

public:
	struct SourceChoice {
		QString name;
		QString uuid;
	};

	explicit CloneController(obs::CanvasClone &engine, QObject *parent = nullptr);

	obs_canvas *canvas() const;
	QString uuid() const;
	uint32_t width() const;
	uint32_t height() const;
	long long color() const;
	void updateSettings(obs_data *settings);
	int replacementCount() const;
	QVector<SourceChoice> sourceChoices() const;
	QVector<QPair<QString, QString>> replacements() const;
	void setReplacement(int index, bool replacement, const QString &name);
	QString storedString(const QString &key) const;
	bool storedBool(const QString &key, bool fallback) const;
	void setStoredString(const QString &key, const QString &value);
	void setStoredBool(const QString &key, bool value);
	QVector<model::SavedProjector> savedProjectors() const;
	void setSavedProjectors(const QVector<model::SavedProjector> &projectors);
	void screenshot();

signals:
	void sourceAdded(const QString &name, const QString &uuid);
	void sourceRemoved(const QString &name);
	void replacementsChanged();

private:
	obs::CanvasClone &engine_;
};

} // namespace fiji::controller
