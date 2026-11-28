#pragma once

// OBS adapter: the properties of one source (or filter, or transition) as a model::PropertyForm. It builds the
// form from obs_source_properties, writes each change to the source's settings (running the properties' "modified"
// callbacks, which may show or hide other fields), presses buttons, and rebuilds when OBS says the properties
// changed or the source went away. UI thread; free of obs.h.

#include "../model/property-form.hpp"

#include <QObject>
#include <functional>

struct obs_source;
struct obs_weak_source;
struct obs_properties;
struct calldata;

namespace fiji::obs {

class PropertySession : public QObject {
	Q_OBJECT

public:
	explicit PropertySession(QObject *parent = nullptr);
	~PropertySession() override;

	// What to show when the shown source goes away: the selected source (a new reference), or null.
	std::function<obs_source *()> fallback;

	void show(obs_source *source); // null: nothing
	const model::PropertyForm &form() const { return form_; }

	void setValue(const QString &field, const QVariant &value);
	void press(const QString &field); // a button (not a web page one)

signals:
	void formChanged(const fiji::model::PropertyForm &form);  // a new form: draw it again
	void visibilityChanged(const QHash<QString, bool> &changes);

private:
	void release();
	void refreshVisibility();
	static void update_properties(void *data, calldata *cd);
	static void properties_remove(void *data, calldata *cd);

	obs_weak_source *source_ = nullptr;
	obs_properties *properties_ = nullptr;
	model::PropertyForm form_;
	QHash<QString, bool> visible_;
};

} // namespace fiji::obs
