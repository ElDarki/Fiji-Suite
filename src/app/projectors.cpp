#include "projectors.hpp"

#include <obs.hpp>

#include <QMetaObject>
#include <QObject>

#include <vector>

namespace fiji::app {

namespace {

// Lives as the projector's child; forwards the source's signals to it on the UI thread.
class SourceWatch : public QObject {
public:
	SourceWatch(obs_source_t *source, view::Projector *projector) : QObject(projector), projector_(projector)
	{
		auto handler = obs_source_get_signal_handler(source);
		signals_.emplace_back(handler, "rename", renamed, this);
		signals_.emplace_back(handler, "remove", gone, this);
		signals_.emplace_back(handler, "destroy", gone, this);
	}

private:
	static void renamed(void *data, calldata_t *params)
	{
		auto watch = static_cast<SourceWatch *>(data);
		const QString oldName = QString::fromUtf8(calldata_string(params, "prev_name"));
		const QString newName = QString::fromUtf8(calldata_string(params, "new_name"));
		QMetaObject::invokeMethod(watch->projector_, "RenameProjector", Q_ARG(QString, oldName), Q_ARG(QString, newName));
	}
	static void gone(void *data, calldata_t *)
	{
		QMetaObject::invokeMethod(static_cast<SourceWatch *>(data)->projector_, "SourceGone");
	}

	view::Projector *projector_;
	std::vector<OBSSignal> signals_;
};

} // namespace

view::Projector *openProjector(obs_canvas_t *canvas, obs_source_t *source, int monitor,
			       std::function<void(view::Projector *projector)> deleteProjector)
{
	view::ProjectorTarget target;
	if (source) {
		target.kind = obs_source_is_scene(source) ? view::ProjectorTarget::Kind::Scene : view::ProjectorTarget::Kind::Source;
		target.id = QString::fromUtf8(obs_source_get_uuid(source));
		target.name = QString::fromUtf8(obs_source_get_name(source));
	} else if (canvas) {
		target.kind = view::ProjectorTarget::Kind::Canvas;
		target.id = QString::fromUtf8(obs_canvas_get_uuid(canvas));
		target.name = QString::fromUtf8(obs_canvas_get_name(canvas));
		target.canvasSize = [weak = OBSGetWeakRef(canvas)]() {
			OBSCanvas c = OBSGetStrongRef(weak);
			obs_video_info ovi = {};
			if (c && obs_canvas_get_video_info(c, &ovi)) {
				return QSize(int(ovi.base_width), int(ovi.base_height));
			}
			return QSize();
		};
	}
	auto projector = new view::Projector(target, monitor, std::move(deleteProjector));
	if (source) {
		new SourceWatch(source, projector);
	}
	return projector;
}

} // namespace fiji::app
