#pragma once

// MODEL layer: a settings form as OBS describes it (a source's or filter's properties), in plain data: what each
// field is, its value, and whether it shows. obs::PropertySession builds it from obs_properties and applies the
// changes; view::PropertyFormWidget draws it. Qt Core only.

#include <QHash>
#include <QList>
#include <QString>
#include <QVariant>

namespace fiji::model {

enum class FieldKind {
	Bool,
	Int,
	Float,
	Text,          // one line
	Password,
	MultilineText,
	Info,          // read-only text (a note, a warning or an error)
	List,          // a choice among items (editable for some string lists)
	Group,         // a box of fields, optionally with its own check box
	Color,
	ColorAlpha,
	Button,
	Path,
	Unsupported,   // fonts, editable lists, frame rates: not shown (as before)
};

enum class InfoLevel { Normal, Warning, Error };
enum class ListFormat { Int, Float, String };
enum class PathKind { Directory, File, SaveFile };

struct ListItem {
	QString label;
	QVariant value; // qlonglong, double or QString, by the list's format
};

struct Field {
	QString name;
	FieldKind kind = FieldKind::Unsupported;
	QString label;
	QString tooltip; // OBS's long description
	bool visible = true;
	bool enabled = true;
	QVariant value;  // bool, qlonglong, double, QString or a colour (qlonglong, OBS's packed int)

	// numbers
	bool slider = false;
	double min = 0, max = 0, step = 1;
	QString suffix;
	// info
	InfoLevel level = InfoLevel::Normal;
	bool wordWrap = true;
	// lists
	ListFormat format = ListFormat::String;
	bool editable = false;
	QList<ListItem> items;
	// groups
	bool checkable = false;
	QList<Field> children;
	// paths
	PathKind pathKind = PathKind::File;
	QString filter, defaultPath;
	// buttons
	QString url; // a button that opens a web page (after asking), when set
};

struct PropertyForm {
	bool hasSource = false;
	QString title;    // the source's name ("Camera → Color Correction" for a filter)
	QString typeName; // "Video Capture Device"
	bool darkTheme = false;
	QList<Field> fields;
};

// name -> visible, for every field of the form, groups' fields included.
QHash<QString, bool> visibilityOf(const QList<Field> &fields);
// Only what changed between two visibility maps (a field that disappeared counts as hidden).
QHash<QString, bool> visibilityChanges(const QHash<QString, bool> &before, const QHash<QString, bool> &after);
// A button's web page may open only over http or https.
bool isOpenableUrl(const QString &url);

} // namespace fiji::model
