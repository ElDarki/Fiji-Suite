#include "clone-controller.hpp"
#include "../obs/canvas-clone.hpp"

namespace fiji::controller {

CloneController::CloneController(obs::CanvasClone &engine, QObject *parent) : QObject(parent), engine_(engine)
{
	connect(&engine_, &obs::CanvasClone::sourceAdded, this, &CloneController::sourceAdded);
	connect(&engine_, &obs::CanvasClone::sourceRemoved, this, &CloneController::sourceRemoved);
	connect(&engine_, &obs::CanvasClone::replacementsChanged, this, &CloneController::replacementsChanged);
}

obs_canvas *CloneController::canvas() const { return engine_.canvas(); }
QString CloneController::uuid() const { return engine_.uuid(); }
uint32_t CloneController::width() const { return engine_.width(); }
uint32_t CloneController::height() const { return engine_.height(); }
long long CloneController::color() const { return engine_.color(); }
void CloneController::updateSettings(obs_data *settings) { engine_.updateSettings(settings); }
int CloneController::replacementCount() const { return obs::CanvasClone::Replacements; }

QVector<CloneController::SourceChoice> CloneController::sourceChoices() const
{
	QVector<SourceChoice> out;
	for (const auto &c : engine_.sourceChoices()) {
		out.append({c.name, c.uuid});
	}
	return out;
}

QVector<QPair<QString, QString>> CloneController::replacements() const { return engine_.replacements(); }
void CloneController::setReplacement(int index, bool replacement, const QString &name) { engine_.setReplacement(index, replacement, name); }
QString CloneController::storedString(const QString &key) const { return engine_.storedString(key); }
bool CloneController::storedBool(const QString &key, bool fallback) const { return engine_.storedBool(key, fallback); }
void CloneController::setStoredString(const QString &key, const QString &value) { engine_.setStoredString(key, value); }
void CloneController::setStoredBool(const QString &key, bool value) { engine_.setStoredBool(key, value); }
QVector<model::SavedProjector> CloneController::savedProjectors() const { return engine_.savedProjectors(); }
void CloneController::setSavedProjectors(const QVector<model::SavedProjector> &projectors) { engine_.setSavedProjectors(projectors); }
void CloneController::screenshot() { engine_.screenshot(); }

} // namespace fiji::controller
