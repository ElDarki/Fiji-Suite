#include "../view/name-dialog.hpp"
#include "../model/display-fit.hpp"
#include "../view/icons.hpp"
#include "../view/color.hpp"
#include "../view/widgets/focus-scroll-spinbox.hpp"
#include "../view/widgets/scene-list-widget-item.hpp"
#include "../utils/widgets/source-tree.hpp"
#include "canvas-dock.hpp"
#include "sources-dock.hpp"
#include <graphics/matrix4.h>
#include <obs-frontend-api.h>
#include <obs-module.h>
#include <QComboBox>
#include <QDockWidget>
#include <QFileInfo>
#include <QGroupBox>
#include <QGuiApplication>
#include <QLabel>
#include <QListView>
#include <QListWidget>
#include <QMainWindow>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QPushButton>
#include <QScreen>
#include <QSettings>
#include <QSpinBox>
#include <QSplitter>
#include <QToolBar>
#include <QUrlQuery>
#include <QWidgetAction>
#include <obs-websocket-api.h>
#include <util/dstr.h>
#include <util/platform.h>

#define HANDLE_RADIUS 4.0f
#define HELPER_ROT_BREAKPONT 45.0f
#define SPACER_LABEL_MARGIN 6.0f

std::list<CanvasDock *> canvas_docks;

extern QTabBar *modesTabBar;
void fiji_emit_event(const char *event, obs_data_t *data);
bool fiji_events_wanted();

CanvasDock::CanvasDock(obs_data_t *settings_, QWidget *parent)
	: QFrame(parent),
	  preview(new fiji::app::ObsDisplayWidget(this)),
	  eventFilter(BuildEventFilter())
{
	settings = settings_;
	editor_ = std::make_unique<fiji::obs::CanvasEditor>(editorState_, fiji::obs::CanvasEditor::Host{
		[this] { return preview->size(); },
		[this] {
			auto s = obs_weak_source_get_source(source);
			QSize size(int(obs_source_get_width(s)), int(obs_source_get_height(s)));
			obs_source_release(s);
			return size;
		},
		[this] {
			auto s = obs_weak_source_get_source(source);
			QSize size(int(obs_source_get_base_width(s)), int(obs_source_get_base_height(s)));
			obs_source_release(s);
			return size;
		},
		[this] { return cursor().shape(); }, [this](Qt::CursorShape shape) { setCursor(shape); },
		[this] { unsetCursor(); }});
	auto c = color_from_int(obs_data_get_int(settings, "color"));
	setStyleSheet(QString::fromUtf8("#contextContainer { border: 2px solid %1}").arg(c.name(QColor::HexRgb)));

	canvas_width = (uint32_t)obs_data_get_int(settings, "width");
	if (canvas_width < 1) {
		canvas_width = 1080;
	}
	canvas_height = (uint32_t)obs_data_get_int(settings, "height");
	if (canvas_height < 1) {
		canvas_height = 1920;
	}

	canvas_name = obs_data_get_string(settings, "name");
	if (canvas_name.empty()) {
		canvas_name = "Vertical";
	}

	canvas = obs_get_canvas_by_name(canvas_name.c_str());
	if (canvas && obs_canvas_removed(canvas)) {
		obs_canvas_release(canvas);
		canvas = nullptr;
	} else if (canvas && obs_canvas_get_flags(canvas) != PROGRAM) {
		obs_frontend_remove_canvas(canvas);
		obs_canvas_remove(canvas);
		obs_canvas_release(canvas);
		canvas = nullptr;
	}
	if (!canvas) {
		canvas = obs_get_canvas_by_uuid(obs_data_get_string(settings, "uuid"));
		if (canvas) {
			if (obs_canvas_removed(canvas)) {
				obs_canvas_release(canvas);
				canvas = nullptr;
			} else if (obs_canvas_get_flags(canvas) != PROGRAM) {
				obs_frontend_remove_canvas(canvas);
				obs_canvas_remove(canvas);
				obs_canvas_release(canvas);
				canvas = nullptr;
			} else {
				std::string name = obs_canvas_get_name(canvas);
				if (name != canvas_name) {
					obs_canvas_set_name(canvas, canvas_name.c_str());
				}
			}
		}
	}
	auto vf = VIDEO_FORMAT_NONE;
	std::string cf = obs_data_get_string(settings, "color_format");
	if (cf == "NV12") {
		vf = VIDEO_FORMAT_NV12;
	} else if (cf == "I420") {
		vf = VIDEO_FORMAT_I420;
	} else if (cf == "I444") {
		vf = VIDEO_FORMAT_I444;
	} else if (cf == "P010") {
		vf = VIDEO_FORMAT_P010;
	} else if (cf == "I010") {
		vf = VIDEO_FORMAT_I010;
	} else if (cf == "P216") {
		vf = VIDEO_FORMAT_P216;
	} else if (cf == "P416") {
		vf = VIDEO_FORMAT_P416;
	} else if (cf == "BGRA" || cf == "RGBA") {
		vf = VIDEO_FORMAT_BGRA;
	}
	if (canvas) {
		obs_video_info ovi;
		if (!obs_canvas_get_video_info(canvas, &ovi) ||
		    (ovi.base_width != canvas_width || ovi.base_height != canvas_height || ovi.output_width != canvas_width ||
		     ovi.output_height != canvas_height || (vf != VIDEO_FORMAT_NONE && ovi.output_format != vf))) {
			obs_get_video_info(&ovi);
			ovi.base_height = canvas_height;
			ovi.base_width = canvas_width;
			ovi.output_height = canvas_height;
			ovi.output_width = canvas_width;
			if (vf != VIDEO_FORMAT_NONE) {
				ovi.output_format = vf;
			}
			if (obs_canvas_reset_video(canvas, &ovi)) {
				blog(LOG_INFO, "[Fiji Suite] Canvas '%s' reset video %ux%u", obs_canvas_get_name(canvas),
				     canvas_width, canvas_height);
			} else {
				blog(LOG_ERROR, "[Fiji Suite] Failed to reset video on canvas '%s'",
				     obs_canvas_get_name(canvas));
			}
		}
		if (strcmp(obs_data_get_string(settings, "uuid"), "") == 0) {
			obs_data_set_string(settings, "uuid", obs_canvas_get_uuid(canvas));
		}
	} else {
		obs_video_info ovi;
		obs_get_video_info(&ovi);
		ovi.base_height = canvas_height;
		ovi.base_width = canvas_width;
		ovi.output_height = canvas_height;
		ovi.output_width = canvas_width;
		if (vf != VIDEO_FORMAT_NONE) {
			ovi.output_format = vf;
		}
		canvas = obs_frontend_add_canvas(canvas_name.c_str(), &ovi, PROGRAM);
		blog(LOG_INFO, "[Fiji Suite] Add frontend canvas '%s' %ux%u", canvas_name.c_str(), canvas_width,
		     canvas_height);
		if (canvas) {
			obs_data_set_string(settings, "uuid", obs_canvas_get_uuid(canvas));
			obs_data_set_int(settings, "width", canvas_width);
			obs_data_set_int(settings, "height", canvas_height);
		}
	}
	if (canvas) {
		auto sh = obs_canvas_get_signal_handler(canvas);
		signal_handler_connect(sh, "source_add", source_add, this);
	}

	LoadUI();
}

CanvasDock::CanvasDock(const char *canvas_name_, QWidget *parent)
	: QFrame(parent),
	  preview(new fiji::app::ObsDisplayWidget(this)),
	  eventFilter(BuildEventFilter()),
	  canvas_name(canvas_name_)
{
	editor_ = std::make_unique<fiji::obs::CanvasEditor>(editorState_, fiji::obs::CanvasEditor::Host{
		[this] { return preview->size(); },
		[this] {
			auto s = obs_weak_source_get_source(source);
			QSize size(int(obs_source_get_width(s)), int(obs_source_get_height(s)));
			obs_source_release(s);
			return size;
		},
		[this] {
			auto s = obs_weak_source_get_source(source);
			QSize size(int(obs_source_get_base_width(s)), int(obs_source_get_base_height(s)));
			obs_source_release(s);
			return size;
		},
		[this] { return cursor().shape(); }, [this](Qt::CursorShape shape) { setCursor(shape); },
		[this] { unsetCursor(); }});
	LoadUI();
}

bool CanvasDock::save_undo_source_enum(obs_scene_t * /* scene */, obs_sceneitem_t *item, void *p)
{
	obs_source_t *source = obs_sceneitem_get_source(item);
	if (obs_obj_is_private(source) && !obs_source_removed(source)) {
		return true;
	}

	obs_data_array_t *array = (obs_data_array_t *)p;

	/* check if the source is already stored in the array */
	const char *name = obs_source_get_name(source);
	const size_t count = obs_data_array_count(array);
	for (size_t i = 0; i < count; i++) {
		OBSDataAutoRelease sourceData = obs_data_array_item(array, i);
		if (strcmp(name, obs_data_get_string(sourceData, "name")) == 0) {
			return true;
		}
	}

	if (obs_source_is_group(source)) {
		obs_scene_enum_items(obs_group_from_source(source), save_undo_source_enum, p);
	}

	OBSDataAutoRelease source_data = obs_save_source(source);
	obs_data_array_push_back(array, source_data);
	return true;
}

static bool undoing = false;

void CanvasDock::undo_redo_scene(const char *json)
{
	OBSDataAutoRelease base = obs_data_create_from_json(json);
	OBSDataArrayAutoRelease array = obs_data_get_array(base, "array");
	std::vector<OBSSource> sources;

	/* create missing sources */
	const size_t count = obs_data_array_count(array);
	sources.reserve(count);

	undoing = true;

	for (size_t i = 0; i < count; i++) {
		OBSDataAutoRelease data = obs_data_array_item(array, i);
		const char *name = obs_data_get_string(data, "name");
		const char *canvas_uuid = obs_data_get_string(data, "canvas_uuid");
		obs_canvas_t *canvas = nullptr;
		if (canvas_uuid && canvas_uuid[0] != '\0') {
			canvas = obs_get_canvas_by_uuid(canvas_uuid);
		}

		OBSSourceAutoRelease source = canvas ? obs_canvas_get_source_by_name(canvas, name) : obs_get_source_by_name(name);
		obs_canvas_release(canvas);
		if (!source) {
			source = obs_load_source(data);
		}

		sources.push_back(source.Get());

		/* update scene/group settings to restore their
					* contents to their saved settings */
		obs_scene_t *scene = obs_group_or_scene_from_source(source);
		if (scene) {
			OBSDataAutoRelease scene_settings = obs_data_get_obj(data, "settings");
			obs_source_update(source, scene_settings);
		}
	}

	/* actually load sources now */
	for (obs_source_t *source : sources) {
		obs_source_load2(source);
	}

	undoing = false;
}

std::string CanvasDock::backup_scene(obs_scene_t *scene)
{
	OBSDataArrayAutoRelease backup_array = obs_data_array_create();
	obs_scene_enum_items(scene, save_undo_source_enum, backup_array);
	auto scene_source = obs_scene_get_source(scene);
	OBSDataAutoRelease undo_scene_data = obs_save_source(scene_source);
	obs_data_array_push_back(backup_array, undo_scene_data);
	OBSDataAutoRelease backup_data = obs_data_create();
	obs_data_set_array(backup_data, "array", backup_array);
	return obs_data_get_json(backup_data);
}

void CanvasDock::LoadUI()
{
	setAcceptDrops(true);

	setObjectName(QStringLiteral("contextContainer"));
	setContentsMargins(0, 0, 0, 0);

	canvas_split = new SwitchingSplitter;
	canvas_split->setContentsMargins(0, 0, 0, 0);
	auto l = new QBoxLayout(QBoxLayout::TopToBottom, this);
	l->setContentsMargins(0, 0, 0, 0);
	setLayout(l);
	l->addWidget(canvas_split);
	canvas_split->setOrientation(Qt::Vertical);

	auto canvas_preview = new QWidget;
	canvas_preview->setObjectName(QStringLiteral("canvasPreview"));
	auto cwl = new QVBoxLayout;
	canvas_preview->setLayout(cwl);
	if (!settings) {
		auto canvas_combo_layout = new QHBoxLayout;
		sceneCombo = new QComboBox;
		connect(sceneCombo, &QComboBox::currentTextChanged, [this]() { SwitchScene(sceneCombo->currentText()); });
		canvas_combo_layout->addWidget(sceneCombo);

		auto addButton = new QPushButton;
		addButton->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Maximum);
		addButton->setIcon(QIcon(":/res/images/add.png"));
		addButton->setProperty("themeID", "addIconSmall");
		addButton->setProperty("class", "icon-plus");
		addButton->setProperty("toolButton", true);
		addButton->setFlat(false);
		connect(addButton, &QPushButton::clicked, [this] { AddScene("", true); });
		canvas_combo_layout->addWidget(addButton);

		auto removeButton = new QPushButton();
		removeButton->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Maximum);
		removeButton->setIcon(QIcon(":/res/images/list_remove.png"));
		removeButton->setProperty("themeID", "removeIconSmall");
		removeButton->setProperty("class", "icon-minus");
		removeButton->setProperty("toolButton", true);
		removeButton->setFlat(false);
		connect(removeButton, &QPushButton::clicked, [this] {
			auto source = obs_canvas_get_source_by_name(canvas, sceneCombo->currentText().toUtf8().constData());
			if (!source) {
				return;
			}
			QMessageBox mb(QMessageBox::Question,
				       QString::fromUtf8(obs_frontend_get_locale_string("ConfirmRemove.Title")),
				       QString::fromUtf8(obs_frontend_get_locale_string("ConfirmRemove.Text"))
					       .arg(QString::fromUtf8(obs_source_get_name(source))),
				       QMessageBox::StandardButtons(QMessageBox::Yes | QMessageBox::No));
			mb.setDefaultButton(QMessageBox::NoButton);
			if (mb.exec() == QMessageBox::Yes) {
				obs_source_remove(source);
			}
			obs_source_release(source);
		});
		canvas_combo_layout->addWidget(removeButton);

		auto propsButton = new QPushButton();
		propsButton->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Maximum);
		propsButton->setIcon(QIcon(":/settings/images/settings/general.svg"));
		propsButton->setProperty("themeID", "propertiesIconSmall");
		propsButton->setProperty("class", "icon-gear");
		propsButton->setProperty("toolButton", true);
		propsButton->setFlat(false);
		connect(propsButton, &QPushButton::clicked, [this] {
			auto source = obs_get_source_by_name(sceneCombo->currentText().toUtf8().constData());
			if (!source) {
				return;
			}
			obs_frontend_open_source_properties(source);
		});
		canvas_combo_layout->addWidget(propsButton);

		cwl->addLayout(canvas_combo_layout);
	}
	// The preview fills the dock. In studio mode a transition column and the program view sit beside it.
	if (settings) {
		auto studioHeader = new QHBoxLayout;
		studioHeader->setContentsMargins(0, 0, 0, 0);
		studioHeader->addStretch(1);
		studioModeButton = new QPushButton(QString::fromUtf8(obs_module_text("StudioMode")));
		studioModeButton->setCheckable(true);
		connect(studioModeButton, &QPushButton::toggled, this, [this](bool checked) { SetStudioMode(checked); });
		studioHeader->addWidget(studioModeButton);
		cwl->addLayout(studioHeader);
	}
	auto studioLayout = new QHBoxLayout;
	studioLayout->setContentsMargins(0, 0, 0, 0);

	auto previewColumn = new QVBoxLayout;
	previewColumn->setContentsMargins(0, 0, 0, 0);
	previewLabel = new QLabel(QString::fromUtf8(obs_module_text("StudioModePreview")));
	previewLabel->setAlignment(Qt::AlignCenter);
	previewLabel->setVisible(false);
	previewColumn->addWidget(previewLabel);
	previewColumn->addWidget(preview, 1);
	studioLayout->addLayout(previewColumn, 1);

	studioTransitionPanel = new QWidget;
	auto transitionColumn = new QVBoxLayout;
	transitionColumn->setContentsMargins(4, 0, 4, 0);
	auto transitionButton = new QPushButton(QString::fromUtf8(obs_module_text("StudioModeTransition")));
	connect(transitionButton, &QPushButton::clicked, this, [this] { TransitionToProgram(); });
	transitionColumn->addStretch(1);
	transitionColumn->addWidget(transitionButton);
	transitionColumn->addStretch(1);
	studioTransitionPanel->setLayout(transitionColumn);
	studioTransitionPanel->setVisible(false);
	studioLayout->addWidget(studioTransitionPanel);

	programPanel = new QWidget;
	auto programColumn = new QVBoxLayout;
	programColumn->setContentsMargins(0, 0, 0, 0);
	auto programLabel = new QLabel(QString::fromUtf8(obs_module_text("StudioModeProgram")));
	programLabel->setAlignment(Qt::AlignCenter);
	programColumn->addWidget(programLabel);
	programDisplay = new fiji::app::ObsDisplayWidget(this);
	programDisplay->setObjectName(QStringLiteral("program"));
	programDisplay->setMinimumSize(QSize(24, 24));
	programDisplay->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
	connect(programDisplay, &fiji::app::ObsDisplayWidget::DisplayCreated,
		[this]() { editor_->attachProgram(programDisplay->GetDisplay()); });
	programColumn->addWidget(programDisplay, 1);
	programPanel->setLayout(programColumn);
	programPanel->setVisible(false);
	studioLayout->addWidget(programPanel, 1);

	cwl->addLayout(studioLayout, 1);

	//setLayout(mainLayout);

	preview->setObjectName(QStringLiteral("preview"));
	preview->setMinimumSize(QSize(24, 24));
	QSizePolicy sizePolicy1(QSizePolicy::Expanding, QSizePolicy::Expanding);
	sizePolicy1.setHorizontalStretch(0);
	sizePolicy1.setVerticalStretch(0);
	sizePolicy1.setHeightForWidth(preview->sizePolicy().hasHeightForWidth());
	preview->setSizePolicy(sizePolicy1);

	preview->setMouseTracking(true);
	preview->setFocusPolicy(Qt::StrongFocus);
	preview->installEventFilter(eventFilter.get());

	preview->show();
	connect(preview, &fiji::app::ObsDisplayWidget::DisplayCreated,
		[this]() { editor_->attachPreview(preview->GetDisplay()); });

	previewDisabledWidget = new QFrame;
	auto lv = new QVBoxLayout;

	auto enablePreviewButton =
		new QPushButton(QString::fromUtf8(obs_frontend_get_locale_string("Basic.Main.PreviewConextMenu.Enable")));
	connect(enablePreviewButton, &QPushButton::clicked, [this] {
		preview_disabled = false;
		obs_display_set_enabled(preview->GetDisplay(), true);
		preview->setVisible(true);
		previewDisabledWidget->setVisible(false);
	});
	lv->addWidget(enablePreviewButton);

	previewDisabledWidget->setLayout(lv);

	previewDisabledWidget->setVisible(preview_disabled);
	cwl->addWidget(previewDisabledWidget);
	canvas_split->addWidget(canvas_preview);

	//obs_display_set_enabled(preview->GetDisplay(), !preview_disabled);

	auto addNudge = [this](const QKeySequence &seq, MoveDir direction, int distance) {
		QAction *nudge = new QAction(preview);
		nudge->setShortcut(seq);
		nudge->setShortcutContext(Qt::WidgetShortcut);
		preview->addAction(nudge);
		connect(nudge, &QAction::triggered, [this, distance, direction]() { editor_->nudge(distance, direction); });
	};

	addNudge(Qt::Key_Up, MoveDir::Up, 1);
	addNudge(Qt::Key_Down, MoveDir::Down, 1);
	addNudge(Qt::Key_Left, MoveDir::Left, 1);
	addNudge(Qt::Key_Right, MoveDir::Right, 1);
	addNudge(Qt::SHIFT | Qt::Key_Up, MoveDir::Up, 10);
	addNudge(Qt::SHIFT | Qt::Key_Down, MoveDir::Down, 10);
	addNudge(Qt::SHIFT | Qt::Key_Left, MoveDir::Left, 10);
	addNudge(Qt::SHIFT | Qt::Key_Right, MoveDir::Right, 10);

	QAction *deleteAction = new QAction(preview);
	connect(deleteAction, &QAction::triggered, [this]() {
		obs_sceneitem_t *sceneItem = fiji::obs::CanvasEditor::selectedItem(scene);
		if (!sceneItem) {
			return;
		}
		auto scene = obs_sceneitem_get_scene(sceneItem);
		if (!scene) {
			return;
		}
		QMessageBox mb(QMessageBox::Question, QString::fromUtf8(obs_frontend_get_locale_string("ConfirmRemove.Title")),
			       QString::fromUtf8(obs_frontend_get_locale_string("ConfirmRemove.Text"))
				       .arg(QString::fromUtf8(obs_source_get_name(obs_sceneitem_get_source(sceneItem)))),
			       QMessageBox::StandardButtons(QMessageBox::Yes | QMessageBox::No));
		mb.setDefaultButton(QMessageBox::NoButton);
		if (mb.exec() == QMessageBox::Yes) {
			std::string undo_json = backup_scene(scene);
			obs_sceneitem_remove(sceneItem);
			std::string redo_json = backup_scene(scene);
			auto undoName = QString::fromUtf8(obs_frontend_get_locale_string("Undo.Delete"))
						.arg(QString::fromUtf8(obs_source_get_name(obs_sceneitem_get_source(sceneItem))));
			obs_frontend_add_undo_redo_action(undoName.toUtf8().constData(), undo_redo_scene, undo_redo_scene,
							  undo_json.c_str(), redo_json.c_str(), false);
		}
	});
#ifdef __APPLE__
	deleteAction->setShortcut({Qt::Key_Backspace});
#else
	deleteAction->setShortcut({Qt::Key_Delete});
#endif
	deleteAction->setShortcutContext(Qt::WidgetShortcut);
	preview->addAction(deleteAction);

	if (settings) {
		panel_split = new SwitchingSplitter;
		panel_split->setObjectName(QStringLiteral("panelSplit"));
		panel_split->setContentsMargins(0, 0, 0, 0);
		auto scenesGroup = new QGroupBox(QString::fromUtf8(obs_module_text("Scenes")));
		scenesGroup->setObjectName(QStringLiteral("scenesGroup"));
		scenesGroup->setContentsMargins(0, 0, 0, 0);
		auto scenesGroupLayout = new QVBoxLayout();
		scenesGroupLayout->setContentsMargins(0, 0, 0, 0);
		scenesGroupLayout->setSpacing(0);
		scenesGroup->setLayout(scenesGroupLayout);
		sceneList = new QListWidget();
		//sceneList->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Expanding);
		sceneList->setFrameShape(QFrame::NoFrame);
		sceneList->setFrameShadow(QFrame::Plain);
		sceneList->setSelectionMode(QAbstractItemView::SingleSelection);
		sceneList->setViewMode(QListView::ListMode);
		//sceneList->setResizeMode(QListView::Fixed);
		sceneList->setSelectionMode(QAbstractItemView::SingleSelection);
		sceneList->setContextMenuPolicy(Qt::CustomContextMenu);
		connect(sceneList, &QListWidget::customContextMenuRequested,
			[this](const QPoint &pos) { ShowScenesContextMenu(sceneList->itemAt(pos)); });

		connect(sceneList, &QListWidget::currentItemChanged, [this]() {
			const auto item = sceneList->currentItem();
			if (!item) {
				return;
			}
			SelectScene(item->text());
			if (!item->isSelected()) {
				item->setSelected(true);
			}
		});
		connect(sceneList, &QListWidget::itemSelectionChanged, [this] {
			const auto item = sceneList->currentItem();
			if (!item) {
				return;
			}
			if (!item->isSelected()) {
				item->setSelected(true);
			}
		});

		QAction *renameAction = new QAction(sceneList);
#ifdef __APPLE__
		renameAction->setShortcut({Qt::Key_Return});
#else
		renameAction->setShortcut({Qt::Key_F2});
#endif
		renameAction->setShortcutContext(Qt::WidgetWithChildrenShortcut);
		connect(renameAction, &QAction::triggered, [this]() {
			const auto item = sceneList->currentItem();
			if (!item) {
				return;
			}
			obs_source_t *source = obs_canvas_get_source_by_name(canvas, item->text().toUtf8().constData());
			if (!source) {
				return;
			}
			std::string name = obs_source_get_name(source);
			obs_source_t *s = nullptr;
			do {
				obs_source_release(s);
				if (!NameDialog::AskForName(this, QString::fromUtf8(obs_module_text("SceneName")), name)) {
					break;
				}
				s = obs_canvas_get_source_by_name(canvas, name.c_str());
				if (s) {
					continue;
				}
				obs_source_set_name(source, name.c_str());
			} while (s);
			obs_source_release(source);
		});
		sceneList->addAction(renameAction);

		scenesGroupLayout->addWidget(sceneList);

		auto toolbar = new QToolBar();
		toolbar->setObjectName(QStringLiteral("scenesToolbar"));
		toolbar->setContentsMargins(0, 0, 0, 0);
		toolbar->setIconSize(QSize(16, 16));
		toolbar->setFloatable(false);
		auto a = toolbar->addAction(QIcon(QString::fromUtf8(":/res/images/plus.svg")),
					    QString::fromUtf8(obs_frontend_get_locale_string("Add")), [this] { AddScene(); });
		toolbar->widgetForAction(a)->setProperty("themeID", QVariant(QString::fromUtf8("addIconSmall")));
		toolbar->widgetForAction(a)->setProperty("class", "icon-plus");

		a = toolbar->addAction(QIcon(":/res/images/minus.svg"),
				       QString::fromUtf8(obs_frontend_get_locale_string("RemoveScene")), [this] {
					       auto item = sceneList->currentItem();
					       if (!item) {
						       return;
					       }
					       RemoveScene(item->text());
				       });
		toolbar->widgetForAction(a)->setProperty("themeID", QVariant(QString::fromUtf8("removeIconSmall")));
		toolbar->widgetForAction(a)->setProperty("class", "icon-minus");
		a->setShortcutContext(Qt::WidgetWithChildrenShortcut);
#ifdef __APPLE__
		a->setShortcut({Qt::Key_Backspace});
#else
		a->setShortcut({Qt::Key_Delete});
#endif
		sceneList->addAction(a);
		toolbar->addSeparator();
		a = toolbar->addAction(QIcon(":/res/images/filter.svg"),
				       QString::fromUtf8(obs_frontend_get_locale_string("SceneFilters")), [this] {
					       auto item = sceneList->currentItem();
					       if (!item) {
						       return;
					       }
					       auto s = obs_canvas_get_source_by_name(canvas, item->text().toUtf8().constData());
					       if (!s) {
						       return;
					       }
					       obs_frontend_open_source_filters(s);
					       obs_source_release(s);
				       });
		toolbar->widgetForAction(a)->setProperty("themeID", QVariant(QString::fromUtf8("filtersIcon")));
		toolbar->widgetForAction(a)->setProperty("class", "icon-filter");
		toolbar->addSeparator();
		a = toolbar->addAction(QIcon(":/res/images/up.svg"),
				       QString::fromUtf8(obs_frontend_get_locale_string("MoveSceneUp")),
				       [this] { ChangeSceneIndex(true, -1, 0); });
		toolbar->widgetForAction(a)->setProperty("themeID", QVariant(QString::fromUtf8("upArrowIconSmall")));
		toolbar->widgetForAction(a)->setProperty("class", "icon-up");
		a = toolbar->addAction(QIcon(":/res/images/down.svg"),
				       QString::fromUtf8(obs_frontend_get_locale_string("MoveSceneDown")),
				       [this] { ChangeSceneIndex(true, 1, sceneList->count() - 1); });
		toolbar->widgetForAction(a)->setProperty("themeID", QVariant(QString::fromUtf8("downArrowIconSmall")));
		toolbar->widgetForAction(a)->setProperty("class", "icon-down");
		scenesGroupLayout->addWidget(toolbar);

		panel_split->addWidget(scenesGroup);
	}
	auto sourcesGroup = new QGroupBox(QString::fromUtf8(obs_module_text("Sources")));
	sourcesGroup->setObjectName(QStringLiteral("sourcesGroup"));
	sourcesGroup->setContentsMargins(0, 0, 0, 0);
	auto sourcesGroupLayout = new QVBoxLayout();
	sourcesGroupLayout->setContentsMargins(0, 0, 0, 0);
	sourcesGroup->setLayout(sourcesGroupLayout);
	sourceList = new SourceTree(
		editor_->selectMutex(), editor_->hoveredItems(), [](void *param) { return ((CanvasDock *)param)->scene; }, this, this, this);
	sourceList->setContentsMargins(0, 0, 0, 0);
	sourceList->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Expanding);
	sourceList->setFrameShape(QFrame::NoFrame);
	sourceList->setFrameShadow(QFrame::Plain);
	sourceList->setSelectionMode(QAbstractItemView::ExtendedSelection);
	sourceList->setContextMenuPolicy(Qt::CustomContextMenu);

	sourceList->setDropIndicatorShown(true);
	sourceList->setDragEnabled(true);
	sourceList->setDragDropMode(QAbstractItemView::InternalMove);
	sourceList->setDefaultDropAction(Qt::TargetMoveAction);

	connect(sourceList, &SourceTree::customContextMenuRequested, [this] { ShowSourcesContextMenu(GetCurrentSceneItem()); });

	auto renameAction = new QAction(sourceList);
#ifdef __APPLE__
	renameAction->setShortcut({Qt::Key_Return});
#else
	renameAction->setShortcut({Qt::Key_F2});
#endif
	renameAction->setShortcutContext(Qt::WidgetWithChildrenShortcut);
	connect(renameAction, &QAction::triggered, [this]() {
		obs_sceneitem_t *sceneItem = GetCurrentSceneItem();
		if (!sceneItem) {
			return;
		}
		obs_source_t *source = obs_source_get_ref(obs_sceneitem_get_source(sceneItem));
		if (!source) {
			return;
		}
		obs_canvas_t *canvas = obs_source_get_canvas(source);
		std::string name = obs_source_get_name(source);
		obs_source_t *s = nullptr;
		do {
			obs_source_release(s);
			if (!NameDialog::AskForName(this, QString::fromUtf8(obs_module_text("SourceName")), name)) {
				break;
			}

			s = canvas ? obs_canvas_get_source_by_name(canvas, name.c_str()) : obs_get_source_by_name(name.c_str());
			if (s) {
				continue;
			}
			obs_source_set_name(source, name.c_str());
		} while (s);
		obs_source_release(source);
	});
	sourceList->addAction(renameAction);

	sourcesGroupLayout->addWidget(sourceList);

	auto toolbar = new QToolBar();
	toolbar->setContentsMargins(0, 0, 0, 0);
	toolbar->setObjectName(QStringLiteral("sourcesToolbar"));
	toolbar->setIconSize(QSize(16, 16));
	toolbar->setFloatable(false);
	auto a = toolbar->addAction(QIcon(QString::fromUtf8(":/res/images/plus.svg")),
				    QString::fromUtf8(obs_frontend_get_locale_string("AddSource")), [this] {
					    const auto menu = CreateAddSourcePopupMenu(this);
					    menu->exec(QCursor::pos());
				    });
	toolbar->widgetForAction(a)->setProperty("themeID", QVariant(QString::fromUtf8("addIconSmall")));
	toolbar->widgetForAction(a)->setProperty("class", "icon-plus");

	a = toolbar->addAction(
		QIcon(":/res/images/minus.svg"), QString::fromUtf8(obs_frontend_get_locale_string("RemoveSource")), [this] {
			std::vector<OBSSceneItem> items;
			obs_scene_enum_items(scene, selected_items, &items);
			if (!items.size()) {
				return;
			}
			/* ------------------------------------- */
			/* confirm action with user              */

			bool confirmed = false;

			if (items.size() > 1) {
				QString text = QString::fromUtf8(obs_frontend_get_locale_string("ConfirmRemove.TextMultiple"))
						       .arg(QString::number(items.size()));

				QMessageBox remove_items(this);
				remove_items.setText(text);
				QPushButton *Yes = remove_items.addButton(QString::fromUtf8(obs_frontend_get_locale_string("Yes")),
									  QMessageBox::YesRole);
				remove_items.setDefaultButton(Yes);
				remove_items.addButton(QString::fromUtf8(obs_frontend_get_locale_string("No")),
						       QMessageBox::NoRole);
				remove_items.setIcon(QMessageBox::Question);
				remove_items.setWindowTitle(
					QString::fromUtf8(obs_frontend_get_locale_string("ConfirmRemove.Title")));
				remove_items.exec();

				confirmed = Yes == remove_items.clickedButton();
			} else {
				OBSSceneItem &item = items[0];
				obs_source_t *source = obs_sceneitem_get_source(item);
				if (source) {
					const char *name = obs_source_get_name(source);

					QString text = QString::fromUtf8(obs_frontend_get_locale_string("ConfirmRemove.Text"))
							       .arg(QString::fromUtf8(name));

					QMessageBox remove_source(this);
					remove_source.setText(text);
					QPushButton *Yes = remove_source.addButton(
						QString::fromUtf8(obs_frontend_get_locale_string("Yes")), QMessageBox::YesRole);
					remove_source.setDefaultButton(Yes);
					remove_source.addButton(QString::fromUtf8(obs_frontend_get_locale_string("No")),
								QMessageBox::NoRole);
					remove_source.setIcon(QMessageBox::Question);
					remove_source.setWindowTitle(
						QString::fromUtf8(obs_frontend_get_locale_string("ConfirmRemove.Title")));
					remove_source.exec();
					confirmed = Yes == remove_source.clickedButton();
				}
			}
			if (!confirmed) {
				return;
			}

			std::string undo_json = backup_scene(scene);

			/* ----------------------------------------------- */
			/* remove items                                    */

			for (auto &item : items) {
				obs_sceneitem_remove(item);
			}

			std::string redo_json = backup_scene(scene);

			QString action_name;
			if (items.size() > 1) {
				action_name = QString::fromUtf8(obs_frontend_get_locale_string("Undo.Sources.Multi"))
						      .arg(QString::number(items.size()));
			} else {
				QString str = QString::fromUtf8(obs_frontend_get_locale_string("Undo.Delete"));
				action_name = str.arg(obs_source_get_name(obs_sceneitem_get_source(items[0])));
			}

			obs_frontend_add_undo_redo_action(action_name.toUtf8().constData(), undo_redo_scene, undo_redo_scene,
							  undo_json.c_str(), redo_json.c_str(), false);
		});
	toolbar->widgetForAction(a)->setProperty("themeID", QVariant(QString::fromUtf8("removeIconSmall")));
	toolbar->widgetForAction(a)->setProperty("class", "icon-minus");
	a->setShortcutContext(Qt::WidgetWithChildrenShortcut);
#ifdef __APPLE__
	a->setShortcut({Qt::Key_Backspace});
#else
	a->setShortcut({Qt::Key_Delete});
#endif
	sourceList->addAction(a);
	toolbar->addSeparator();
	a = toolbar->addAction(QIcon(":/res/images/filter.svg"), QString::fromUtf8(obs_frontend_get_locale_string("SourceFilters")),
			       [this] {
				       auto item = GetCurrentSceneItem();
				       auto source = obs_sceneitem_get_source(item);
				       if (source) {
					       obs_frontend_open_source_filters(source);
				       }
			       });
	toolbar->widgetForAction(a)->setProperty("themeID", QVariant(QString::fromUtf8("filtersIcon")));
	toolbar->widgetForAction(a)->setProperty("class", "icon-filter");

	a = toolbar->addAction(QIcon(":/settings/images/settings/general.svg"),
			       QString::fromUtf8(obs_frontend_get_locale_string("SourceProperties")), [this] {
				       auto item = GetCurrentSceneItem();
				       auto source = obs_sceneitem_get_source(item);
				       if (source) {
					       obs_frontend_open_source_properties(source);
				       }
			       });
	toolbar->widgetForAction(a)->setProperty("themeID", QVariant(QString::fromUtf8("propertiesIconSmall")));
	toolbar->widgetForAction(a)->setProperty("class", "icon-gear");

	toolbar->addSeparator();
	a = toolbar->addAction(
		QIcon(":/res/images/up.svg"), QString::fromUtf8(obs_frontend_get_locale_string("MoveSourceUp")), [this] {
			auto item = GetCurrentSceneItem();
			if (!item) {
				return;
			}
			auto scene = obs_sceneitem_get_scene(item);
			if (!scene) {
				return;
			}
			std::string undo_json = backup_scene(scene);
			obs_sceneitem_set_order(item, OBS_ORDER_MOVE_UP);
			std::string redo_json = backup_scene(scene);
			auto undoName = QString::fromUtf8(obs_frontend_get_locale_string("Undo.MoveUp"))
						.arg(QString::fromUtf8(obs_source_get_name(obs_sceneitem_get_source(item))),
						     QString::fromUtf8(obs_source_get_name(obs_scene_get_source(scene))));
			obs_frontend_add_undo_redo_action(undoName.toUtf8().constData(), undo_redo_scene, undo_redo_scene,
							  undo_json.c_str(), redo_json.c_str(), false);
		});
	toolbar->widgetForAction(a)->setProperty("themeID", QVariant(QString::fromUtf8("upArrowIconSmall")));
	toolbar->widgetForAction(a)->setProperty("class", "icon-up");
	a = toolbar->addAction(
		QIcon(":/res/images/down.svg"), QString::fromUtf8(obs_frontend_get_locale_string("MoveSourceDown")), [this] {
			auto item = GetCurrentSceneItem();
			if (!item) {
				return;
			}
			auto scene = obs_sceneitem_get_scene(item);
			if (!scene) {
				return;
			}
			std::string undo_json = backup_scene(scene);
			obs_sceneitem_set_order(item, OBS_ORDER_MOVE_DOWN);
			std::string redo_json = backup_scene(scene);
			auto undoName = QString::fromUtf8(obs_frontend_get_locale_string("Undo.MoveDown"))
						.arg(QString::fromUtf8(obs_source_get_name(obs_sceneitem_get_source(item))),
						     QString::fromUtf8(obs_source_get_name(obs_scene_get_source(scene))));
			obs_frontend_add_undo_redo_action(undoName.toUtf8().constData(), undo_redo_scene, undo_redo_scene,
							  undo_json.c_str(), redo_json.c_str(), false);
		});
	toolbar->widgetForAction(a)->setProperty("themeID", QVariant(QString::fromUtf8("downArrowIconSmall")));
	toolbar->widgetForAction(a)->setProperty("class", "icon-down");

	sourcesGroupLayout->addWidget(toolbar);

	if (settings) {
		panel_split->addWidget(sourcesGroup);
	} else {
		canvas_split->addWidget(sourcesGroup);
	}

	if (settings) {

		auto transitionsGroup = new QGroupBox(QString::fromUtf8(obs_frontend_get_locale_string("Basic.SceneTransitions")));
		transitionsGroup->setObjectName(QStringLiteral("transitionsGroup"));
		transitionsGroup->setContentsMargins(0, 0, 0, 0);
		auto transitionsGroupLayout = new QVBoxLayout();
		transitionsGroupLayout->setContentsMargins(0, 0, 0, 0);
		transitionsGroupLayout->setSpacing(0);
		transitionsGroup->setLayout(transitionsGroupLayout);

		transition = new QComboBox();
		transitionsGroupLayout->addWidget(transition);
		auto hl = new QHBoxLayout();
		hl->addStretch();
		auto addButton = new QPushButton();
		addButton->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Maximum);
		addButton->setAccessibleName(QString::fromUtf8(obs_frontend_get_locale_string("Basic.AddTransition")));
		addButton->setToolTip(QString::fromUtf8(obs_frontend_get_locale_string("Basic.AddTransition")));
		addButton->setIcon(QIcon(":/res/images/add.png"));
		addButton->setProperty("themeID", "addIconSmall");
		addButton->setProperty("class", "icon-plus");
		addButton->setProperty("toolButton", true);
		addButton->setFlat(false);

		connect(addButton, &QPushButton::clicked, [this] {
			auto menu = QMenu(this);
			auto subMenu = menu.addMenu(QString::fromUtf8(obs_module_text("CopyFromMain")));
			struct obs_frontend_source_list frontend_transitions = {};
			obs_frontend_get_transitions(&frontend_transitions);
			for (size_t i = 0; i < frontend_transitions.sources.num; i++) {
				auto tr = frontend_transitions.sources.array[i];
				const char *name = obs_source_get_name(tr);
				auto action = subMenu->addAction(QString::fromUtf8(name));
				if (!obs_is_source_configurable(obs_source_get_id(tr))) {
					action->setEnabled(false);
				}
				for (auto t : transitions) {
					if (strcmp(name, obs_source_get_name(t)) == 0) {
						action->setEnabled(false);
						break;
					}
				}
				connect(action, &QAction::triggered, [this, tr] {
					OBSDataAutoRelease d = obs_save_source(tr);
					OBSSourceAutoRelease t = obs_load_private_source(d);
					if (t) {
						transitions.emplace_back(t);
						auto n = QString::fromUtf8(obs_source_get_name(t));
						transition->addItem(n);
						transition->setCurrentText(n);
					}
				});
			}
			obs_frontend_source_list_free(&frontend_transitions);
			menu.addSeparator();
			size_t idx = 0;
			const char *id;
			while (obs_enum_transition_types(idx++, &id)) {
				if (!obs_is_source_configurable(id)) {
					continue;
				}
				const char *display_name = obs_source_get_display_name(id);

				auto action = menu.addAction(QString::fromUtf8(display_name));
				connect(action, &QAction::triggered, [this, id] {
					OBSSourceAutoRelease t =
						obs_source_create_private(id, obs_source_get_display_name(id), nullptr);
					if (t) {
						std::string name = obs_source_get_name(t);
						while (true) {
							if (!NameDialog::AskForName(
								    this, QString::fromUtf8(obs_module_text("TransitionName")),
								    name)) {
								obs_source_release(t);
								return;
							}
							if (name.empty()) {
								continue;
							}
							bool found = false;
							for (auto tr : transitions) {
								if (strcmp(obs_source_get_name(tr), name.c_str()) == 0) {
									found = true;
									break;
								}
							}
							if (found) {
								continue;
							}

							obs_source_set_name(t, name.c_str());
							break;
						}
						transitions.emplace_back(t);
						auto n = QString::fromUtf8(obs_source_get_name(t));
						transition->addItem(n);
						transition->setCurrentText(n);
						obs_frontend_open_source_properties(t);
					}
				});
			}
			menu.exec(QCursor::pos());
		});

		hl->addWidget(addButton);

		auto removeButton = new QPushButton();
		removeButton->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Maximum);
		removeButton->setAccessibleName(QString::fromUtf8(obs_frontend_get_locale_string("Basic.RemoveTransition")));
		removeButton->setToolTip(QString::fromUtf8(obs_frontend_get_locale_string("Basic.RemoveTransition")));
		removeButton->setIcon(QIcon(":/res/images/list_remove.png"));
		removeButton->setProperty("themeID", "removeIconSmall");
		removeButton->setProperty("class", "icon-minus");
		removeButton->setProperty("toolButton", true);
		removeButton->setFlat(false);

		connect(removeButton, &QPushButton::clicked, [this] {
			QMessageBox mb(QMessageBox::Question,
				       QString::fromUtf8(obs_frontend_get_locale_string("ConfirmRemove.Title")),
				       QString::fromUtf8(obs_frontend_get_locale_string("ConfirmRemove.Text"))
					       .arg(transition->currentText()),
				       QMessageBox::StandardButtons(QMessageBox::Yes | QMessageBox::No));
			mb.setDefaultButton(QMessageBox::NoButton);
			if (mb.exec() != QMessageBox::Yes) {
				return;
			}

			auto n = transition->currentText().toUtf8();
			for (auto it = transitions.begin(); it != transitions.end(); ++it) {
				if (strcmp(n.constData(), obs_source_get_name(it->Get())) == 0) {
					if (!obs_is_source_configurable(obs_source_get_id(it->Get()))) {
						return;
					}
					transitions.erase(it);
					break;
				}
			}
			transition->removeItem(transition->currentIndex());
			if (transition->currentIndex() < 0) {
				transition->setCurrentIndex(0);
			}
		});

		hl->addWidget(removeButton);

		auto propsButton = new QPushButton();
		propsButton->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Maximum);
		propsButton->setAccessibleName(QString::fromUtf8(obs_frontend_get_locale_string("Basic.TransitionProperties")));
		propsButton->setToolTip(QString::fromUtf8(obs_frontend_get_locale_string("Basic.TransitionProperties")));
		propsButton->setIcon(QIcon(":/settings/images/settings/general.svg"));
		propsButton->setProperty("themeID", "menuIconSmall");
		propsButton->setProperty("class", "icon-dots-vert");
		propsButton->setProperty("toolButton", true);
		propsButton->setFlat(false);

		connect(propsButton, &QPushButton::clicked, [this] {
			auto menu = QMenu(this);
			auto action = menu.addAction(QString::fromUtf8(obs_frontend_get_locale_string("Rename")));
			connect(action, &QAction::triggered, [this] {
				auto tn = transition->currentText().toUtf8();
				obs_source_t *t = GetTransition(tn.constData());
				if (!t) {
					return;
				}
				std::string name = obs_source_get_name(t);
				while (true) {
					if (!NameDialog::AskForName(this, QString::fromUtf8(obs_module_text("TransitionName")),
								    name)) {
						return;
					}
					if (name.empty()) {
						continue;
					}
					bool found = false;
					for (auto tr : transitions) {
						if (strcmp(obs_source_get_name(tr), name.c_str()) == 0) {
							found = true;
							break;
						}
					}
					if (found) {
						continue;
					}

					transition->setItemText(transition->currentIndex(), QString::fromUtf8(name.c_str()));
					obs_source_set_name(t, name.c_str());
					break;
				}
			});
			action = menu.addAction(QString::fromUtf8(obs_frontend_get_locale_string("Properties")));
			connect(action, &QAction::triggered, [this] {
				auto tn = transition->currentText().toUtf8();
				auto t = GetTransition(tn.constData());
				if (!t) {
					return;
				}
				obs_frontend_open_source_properties(t);
			});
			menu.exec(QCursor::pos());
		});

		hl->addWidget(propsButton);

		transitionsGroupLayout->addLayout(hl);
		transitionsGroupLayout->addStretch();

		panel_split->addWidget(transitionsGroup);
		panel_split->setCollapsible(0, false);

		canvas_split->addWidget(panel_split);

		LoadTransitions();

		connect(transition, &QComboBox::currentTextChanged, [this, removeButton, propsButton] {
			auto tn = transition->currentText().toUtf8();
			auto t = GetTransition(tn.constData());
			if (!t) {
				return;
			}
			SwapTransition(t);
			bool config = obs_is_source_configurable(obs_source_get_id(t));
			removeButton->setEnabled(config);
			propsButton->setEnabled(config);
		});
	}

	if (settings) {
		if (modesTabBar) {
			auto index = modesTabBar->currentIndex();
			if (index >= 0) {
				auto d = modesTabBar->tabData(modesTabBar->currentIndex());
				if (!d.isNull() && d.isValid() && !d.toString().isEmpty()) {
					LoadMode(d.toString());
				} else {
					LoadMode(modesTabBar->tabText(index));
				}
			}
		}
		LoadScenes();
		LogScenes();

		auto pa = obs_data_get_array(settings, "projectors");
		LoadProjectors(pa);
		obs_data_array_release(pa);
		preview_disabled = obs_data_get_bool(settings, "preview_disabled");
		locked = obs_data_get_bool(settings, "preview_locked");
		SetStudioMode(obs_data_get_bool(settings, "studio_mode"));
		studioSwap = obs_data_get_bool(settings, "studio_swap");

		const QString canvasTitle = QString::fromUtf8(obs_canvas_get_name(canvas));
		std::string hotkeyName = "FijiSuiteTransition";
		hotkeyName += obs_canvas_get_name(canvas);
		transitionHotkey = obs_hotkey_register_frontend(
			hotkeyName.c_str(),
			QString::fromUtf8(obs_module_text("TransitionHotkey")).arg(canvasTitle).toUtf8().constData(),
			[](void *data, obs_hotkey_id, obs_hotkey_t *, bool pressed) {
				if (pressed) {
					QMetaObject::invokeMethod(static_cast<CanvasDock *>(data), "TransitionToProgram",
								  Qt::QueuedConnection);
				}
			},
			this);
		OBSDataArrayAutoRelease transitionKeys = obs_data_get_array(settings, "transition_hotkey");
		obs_hotkey_load(transitionHotkey, transitionKeys);

		hotkeyName = "FijiSuiteStudioMode";
		hotkeyName += obs_canvas_get_name(canvas);
		studioModeHotkey = obs_hotkey_register_frontend(
			hotkeyName.c_str(),
			QString::fromUtf8(obs_module_text("StudioModeHotkey")).arg(canvasTitle).toUtf8().constData(),
			[](void *data, obs_hotkey_id, obs_hotkey_t *, bool pressed) {
				if (pressed) {
					auto dock = static_cast<CanvasDock *>(data);
					QMetaObject::invokeMethod(
						dock, [dock] { dock->SetStudioMode(!dock->studioMode); }, Qt::QueuedConnection);
				}
			},
			this);
		OBSDataArrayAutoRelease studioKeys = obs_data_get_array(settings, "studio_mode_hotkey");
		obs_hotkey_load(studioModeHotkey, studioKeys);
	}
	obs_display_set_enabled(preview->GetDisplay(), !preview_disabled);
	preview->setVisible(!preview_disabled);
	previewDisabledWidget->setVisible(preview_disabled);

	connect(canvas_split, &SwitchingSplitter::splitterMoved, [this] { SaveSettings(); });
	if (panel_split) {
		connect(panel_split, &SwitchingSplitter::splitterMoved, [this] { SaveSettings(); });
	}

	obs_frontend_add_save_callback(save_load, this);
}

bool WindowPositionValid(QRect rect)
{
	for (QScreen *screen : QGuiApplication::screens()) {
		if (screen->availableGeometry().intersects(rect)) {
			return true;
		}
	}
	return false;
}

void CanvasDock::LoadProjectors(obs_data_array_t *pa)
{
	if (!pa) {
		return;
	}
	auto count = obs_data_array_count(pa);
	for (size_t i = 0; i < count; i++) {
		auto p = obs_data_array_item(pa, i);
		if (!p) {
			continue;
		}

		auto monitor = obs_data_get_int(p, "monitor");
		auto source_uuid = obs_data_get_string(p, "source_uuid");
		obs_source_t *source = source_uuid[0] == '\0' ? nullptr : obs_get_source_by_uuid(source_uuid);

		OBSProjector *projector = new OBSProjector(source ? nullptr : canvas, source, monitor,
							   [this](OBSProjector *p) { DeleteProjector(p); });
		obs_source_release(source);

		auto g = obs_data_get_string(p, "geometry");
		if (g[0] != '\0' && monitor < 0) {
			QByteArray byteArray = QByteArray::fromBase64(QByteArray(g));
			projector->restoreGeometry(byteArray);

			if (!WindowPositionValid(projector->normalGeometry())) {
				QRect rect = QGuiApplication::primaryScreen()->geometry();
				projector->setGeometry(QStyle::alignedRect(Qt::LeftToRight, Qt::AlignCenter, size(), rect));
			}

			if (obs_data_get_bool(p, "alwaysOnTopOverridden")) {
				projector->SetIsAlwaysOnTop(obs_data_get_bool(p, "alwaysOnTop"), true);
			}
		}
		projectors.emplace_back(projector);
		obs_data_release(p);
	}
}

CanvasDock::~CanvasDock()
{
	for (auto projector : projectors) {
		delete projector;
	}
	obs_frontend_remove_save_callback(save_load, this);
	canvas_docks.remove(this);
	editor_->detachPreview(preview->GetDisplay());
	editor_->detachProgram(programDisplay->GetDisplay());
	studioMode = false;
	UpdatePreviewShowing();
	if (transitionHotkey != OBS_INVALID_HOTKEY_ID) {
		obs_hotkey_unregister(transitionHotkey);
	}
	if (studioModeHotkey != OBS_INVALID_HOTKEY_ID) {
		obs_hotkey_unregister(studioModeHotkey);
	}
	SaveSettings(true);
	obs_data_release(settings);
	if (canvas) {
		auto sh = obs_canvas_get_signal_handler(canvas);
		if (sh) {
			signal_handler_disconnect(sh, "source_add", source_add, this);
		}
	}
	obs_canvas_release(canvas);

	obs_source_t *oldTransition = obs_weak_source_get_source(source);
	if (oldTransition && obs_source_get_type(oldTransition) == OBS_SOURCE_TYPE_TRANSITION) {
		obs_weak_source_release(source);
		source = nullptr;
		signal_handler_t *handler = obs_source_get_signal_handler(oldTransition);
		signal_handler_disconnect(handler, "transition_stop", transition_override_stop, this);
		obs_source_dec_showing(oldTransition);
		obs_source_dec_active(oldTransition);
	}
	obs_source_release(oldTransition);

	transitions.clear();
}

extern obs_data_t *current_profile_config;

void CanvasDock::SaveSettings(bool closing, QString mode)
{
	if (!settings) {
		if (!closing && current_profile_config) {
			auto state = canvas_split->saveState();
			auto b64 = state.toBase64();
			auto state_chars = b64.constData();
			if (mode.isEmpty() && modesTabBar) {
				auto d = modesTabBar->tabData(modesTabBar->currentIndex());
				if (!d.isNull() && d.isValid() && !d.toString().isEmpty()) {
					mode = d.toString();
				} else {
					mode = modesTabBar->tabText(modesTabBar->currentIndex());
				}
			}
			std::string setting_name = canvas_name + "_canvas_split";
			if (!mode.isEmpty()) {
				setting_name += "_" + mode.toStdString();
			}
			obs_data_set_string(current_profile_config, setting_name.c_str(), state_chars);
			setting_name = canvas_name + "_canvas_split_automatic";
			if (!mode.isEmpty()) {
				setting_name += "_" + mode.toStdString();
			}
			obs_data_set_bool(current_profile_config, setting_name.c_str(), canvas_split->automaticSwitching);
			setting_name = canvas_name + "_canvas_split_horizontal";
			if (!mode.isEmpty()) {
				setting_name += "_" + mode.toStdString();
			}
			obs_data_set_bool(current_profile_config, setting_name.c_str(),
					  canvas_split->orientation() == Qt::Horizontal);
			setting_name = canvas_name + "_canvas_split_order";
			if (!mode.isEmpty()) {
				setting_name += "_" + mode.toStdString();
			}
			obs_data_set_string(current_profile_config, setting_name.c_str(),
					    canvas_split->savePanelOrder().toUtf8().constData());

			obs_data_set_bool(current_profile_config, "preview_disabled", preview_disabled);
			obs_data_set_bool(current_profile_config, "preview_locked", locked);
		}
		return;
	}
	if (!closing) {
		auto pa = obs_data_array_create();
		for (auto projector : projectors) {
			auto p = obs_data_create();
			obs_data_set_string(p, "source_name", projector->GetSourceName());
			obs_data_set_string(p, "source_uuid", projector->GetSourceUuid());
			obs_data_set_int(p, "monitor", projector->GetMonitor());
			obs_data_set_string(p, "geometry", projector->saveGeometry().toBase64().constData());
			if (projector->IsAlwaysOnTopOverridden()) {
				obs_data_set_bool(p, "alwaysOnTop", projector->IsAlwaysOnTop());
			}
			obs_data_set_bool(p, "alwaysOnTopOverridden", projector->IsAlwaysOnTopOverridden());
			obs_data_array_push_back(pa, p);
			obs_data_release(p);
		}
		obs_data_set_array(settings, "projectors", pa);
		obs_data_array_release(pa);

		if (transitionHotkey != OBS_INVALID_HOTKEY_ID) {
			OBSDataArrayAutoRelease keys = obs_hotkey_save(transitionHotkey);
			obs_data_set_array(settings, "transition_hotkey", keys);
		}
		if (studioModeHotkey != OBS_INVALID_HOTKEY_ID) {
			OBSDataArrayAutoRelease keys = obs_hotkey_save(studioModeHotkey);
			obs_data_set_array(settings, "studio_mode_hotkey", keys);
		}

		auto state = canvas_split->saveState();
		auto b64 = state.toBase64();
		auto state_chars = b64.constData();
		if (mode.isEmpty() && modesTabBar) {
			auto d = modesTabBar->tabData(modesTabBar->currentIndex());
			if (!d.isNull() && d.isValid() && !d.toString().isEmpty()) {
				mode = d.toString();
			} else {
				mode = modesTabBar->tabText(modesTabBar->currentIndex());
			}
		}
		std::string setting_name = "canvas_split";
		if (!mode.isEmpty()) {
			setting_name += "_" + mode.toStdString();
		}
		obs_data_set_string(settings, setting_name.c_str(), state_chars);
		setting_name = "canvas_split_automatic";
		if (!mode.isEmpty()) {
			setting_name += "_" + mode.toStdString();
		}
		obs_data_set_bool(settings, setting_name.c_str(), canvas_split->automaticSwitching);
		setting_name = "canvas_split_horizontal";
		if (!mode.isEmpty()) {
			setting_name += "_" + mode.toStdString();
		}
		obs_data_set_bool(settings, setting_name.c_str(), canvas_split->orientation() == Qt::Horizontal);
		setting_name = "canvas_split_order";
		if (!mode.isEmpty()) {
			setting_name += "_" + mode.toStdString();
		}
		obs_data_set_string(settings, setting_name.c_str(), canvas_split->savePanelOrder().toUtf8().constData());
		if (panel_split) {
			state = panel_split->saveState();
			b64 = state.toBase64();
			state_chars = b64.constData();
			setting_name = "panel_split";
			if (!mode.isEmpty()) {
				setting_name += "_" + mode.toStdString();
			}
			obs_data_set_string(settings, setting_name.c_str(), state_chars);
			setting_name = "panel_split_automatic";
			if (!mode.isEmpty()) {
				setting_name += "_" + mode.toStdString();
			}
			obs_data_set_bool(settings, setting_name.c_str(), panel_split->automaticSwitching);
			setting_name = "panel_split_horizontal";
			if (!mode.isEmpty()) {
				setting_name += "_" + mode.toStdString();
			}
			obs_data_set_bool(settings, setting_name.c_str(), panel_split->orientation() == Qt::Horizontal);
			setting_name = "panel_split_order";
			if (!mode.isEmpty()) {
				setting_name += "_" + mode.toStdString();
			}
			obs_data_set_string(settings, setting_name.c_str(), panel_split->savePanelOrder().toUtf8().constData());
		}

		obs_data_set_bool(settings, "preview_disabled", preview_disabled);
		obs_data_set_bool(settings, "preview_locked", locked);
	}

	obs_data_array_t *transition_array = obs_data_array_create();
	for (auto transition : transitions) {
		const char *id = obs_source_get_id(transition);
		if (!obs_is_source_configurable(id)) {
			continue;
		}
		obs_data_t *transition_data = obs_save_source(transition);
		if (!transition_data) {
			continue;
		}
		obs_data_array_push_back(transition_array, transition_data);
		obs_data_release(transition_data);
	}
	obs_data_set_array(settings, "transitions", transition_array);
	obs_data_array_release(transition_array);

	if (transition) {
		obs_data_set_string(settings, "transition", transition->currentText().toUtf8().constData());
	}
}

obs_sceneitem_t *CanvasDock::GetCurrentSceneItem()
{
	return sourceList->Get(GetTopSelectedSourceItem());
}

int CanvasDock::GetTopSelectedSourceItem()
{
	QModelIndexList selectedItems = sourceList->selectionModel()->selectedIndexes();
	return selectedItems.count() ? selectedItems[0].row() : -1;
}

void CanvasDock::ChangeSceneIndex(bool relative, int offset, int invalidIdx)
{
	int idx = sceneList->currentRow();
	if (idx < 0) {
		return;
	}

	auto canvasItem = sceneList->item(idx);
	if (!canvasItem) {
		return;
	}

	if (idx == invalidIdx) {
		return;
	}

	sceneList->blockSignals(true);
	auto item = sceneList->takeItem(idx);
	if (relative) {
		sceneList->insertItem(idx + offset, item);
		sceneList->setCurrentRow(idx + offset);
	} else if (offset == 0) {
		sceneList->insertItem(offset, item);
	} else {
		sceneList->insertItem(sceneList->count(), item);
	}
	item->setSelected(true);
	sceneList->blockSignals(false);
	obs_frontend_save();
}

QListWidget *CanvasDock::GetGlobalScenesList()
{
	auto p = parentWidget();
	if (!p) {
		return nullptr;
	}
	p = p->parentWidget();
	if (!p) {
		return nullptr;
	}
	auto sd = p->findChild<QDockWidget *>(QStringLiteral("scenesDock"));
	if (!sd) {
		return nullptr;
	}
	return sd->findChild<QListWidget *>(QStringLiteral("scenes"));
}

void CanvasDock::AddScene(QString duplicate, bool ask_name)
{
	std::string name = duplicate.isEmpty() ? obs_module_text("Scene") : duplicate.toUtf8().constData();
	obs_source_t *s = obs_canvas_get_source_by_name(canvas, name.c_str());
	int i = 0;
	while (s) {
		obs_source_release(s);
		i++;
		name = obs_module_text("Scene");
		name += " ";
		name += std::to_string(i);
		s = obs_canvas_get_source_by_name(canvas, name.c_str());
	}
	do {
		obs_source_release(s);
		if (ask_name && !NameDialog::AskForName(this, QString::fromUtf8(obs_module_text("SceneName")), name)) {
			break;
		}
		s = obs_canvas_get_source_by_name(canvas, name.c_str());
		if (s) {
			continue;
		}

		obs_source_t *new_scene = nullptr;
		if (!duplicate.isEmpty()) {
			auto origSceneSource = obs_canvas_get_source_by_name(canvas, duplicate.toUtf8().constData());
			if (origSceneSource) {
				auto origScene = obs_scene_from_source(origSceneSource);
				if (origScene) {
					new_scene = obs_scene_get_source(
						obs_scene_duplicate(origScene, name.c_str(), OBS_SCENE_DUP_REFS));
				}
				obs_source_release(origSceneSource);
				if (new_scene) {
					obs_source_save(new_scene);
					obs_source_load(new_scene);
				}
			}
		}
		if (!new_scene) {
			obs_scene_t *ns = obs_canvas_scene_create(canvas, name.c_str());
			new_scene = obs_scene_get_source(ns);
			obs_source_load(new_scene);

			std::string ssn = obs_canvas_get_name(canvas);
			ssn += " ";
			ssn += obs_frontend_get_locale_string("Basic.Hotkeys.SelectScene");
			obs_hotkey_register_source(
				new_scene, "OBSBasic.SelectScene", ssn.c_str(),
				[](void *data, obs_hotkey_id, obs_hotkey_t *key, bool pressed) {
					if (!pressed) {
						return;
					}
					auto p = (CanvasDock *)data;
					auto potential_source = (obs_weak_source_t *)obs_hotkey_get_registerer(key);
					OBSSourceAutoRelease source = obs_weak_source_get_source(potential_source);
					if (source) {
						auto sn = QString::fromUtf8(obs_source_get_name(source));
						QMetaObject::invokeMethod(p, "SwitchScene", Q_ARG(QString, sn), Q_ARG(bool, true));
					}
				},
				this);
			auto sh = obs_source_get_signal_handler(new_scene);
			signal_handler_connect(sh, "rename", source_rename, this);
			signal_handler_connect(sh, "remove", source_remove, this);
		}
		if (fiji_events_wanted()) {
			const auto d = obs_data_create();
			obs_data_set_string(d, "canvas", obs_canvas_get_name(canvas));
			obs_data_set_string(d, "name", obs_source_get_name(new_scene));
			obs_data_set_string(d, "uuid", obs_source_get_uuid(new_scene));
			fiji_emit_event("scene_added", d);
			obs_data_release(d);
		}
		auto sn = QString::fromUtf8(obs_source_get_name(new_scene));
		SelectScene(sn);
		obs_source_release(new_scene);
	} while (ask_name && s);
}

void CanvasDock::RemoveScene(const QString &sceneName)
{
	auto s = obs_canvas_get_source_by_name(canvas, sceneName.toUtf8().constData());
	if (!s) {
		return;
	}
	if (!obs_source_is_scene(s)) {
		obs_source_release(s);
		return;
	}

	QMessageBox mb(QMessageBox::Question, QString::fromUtf8(obs_frontend_get_locale_string("ConfirmRemove.Title")),
		       QString::fromUtf8(obs_frontend_get_locale_string("ConfirmRemove.Text"))
			       .arg(QString::fromUtf8(obs_source_get_name(s))),
		       QMessageBox::StandardButtons(QMessageBox::Yes | QMessageBox::No));
	mb.setDefaultButton(QMessageBox::NoButton);
	if (mb.exec() == QMessageBox::Yes) {
		obs_source_remove(s);
		if (fiji_events_wanted()) {
			const auto d = obs_data_create();
			obs_data_set_string(d, "canvas", obs_canvas_get_name(canvas));
			obs_data_set_string(d, "name", obs_source_get_name(s));
			obs_data_set_string(d, "uuid", obs_source_get_uuid(s));
			fiji_emit_event("scene_removed", d);
			obs_data_release(d);
		}
	}

	obs_source_release(s);
}

void CanvasDock::SwitchScene(const QString &scene_name, bool transition)
{
	auto s = scene_name.isEmpty() ? nullptr : obs_canvas_get_source_by_name(canvas, scene_name.toUtf8().constData());
	if (!obs_source_is_scene(s) && !scene_name.isEmpty()) {
		obs_source_release(s);
		return;
	}
	SetProgramScene(s, transition);
	// In studio mode the preview keeps its own scene. An empty name means a scene in use was
	// removed, which clears both.
	if (!studioMode || scene_name.isEmpty()) {
		SetEditScene(s, scene_name);
	}
	obs_source_release(s);
}

// A scene picked in the UI: goes live straight away, or only to the preview in studio mode.
void CanvasDock::SelectScene(const QString &scene_name)
{
	OBSSourceAutoRelease s = obs_canvas_get_source_by_name(canvas, scene_name.toUtf8().constData());
	if (!obs_source_is_scene(s)) {
		return;
	}
	if (!studioMode || !programScene) {
		SetProgramScene(s, true);
	}
	SetEditScene(s, scene_name);
}

void CanvasDock::TransitionToProgram()
{
	if (!studioMode || !scene) {
		return;
	}
	// keep the outgoing scene alive across the switch so it can go back into the preview
	OBSSource previous = obs_scene_get_source(programScene);
	SetProgramScene(obs_scene_get_source(scene), true);
	if (studioSwap && previous) {
		SetEditScene(previous, QString::fromUtf8(obs_source_get_name(previous)));
	}
}

void CanvasDock::EmitSceneEvent(const char *event, const QString &oldName, const QString &newName)
{
	if (!fiji_events_wanted() || oldName == newName) {
		return;
	}
	OBSDataAutoRelease d = obs_data_create();
	obs_data_set_int(d, "width", canvas_width);
	obs_data_set_int(d, "height", canvas_height);
	obs_data_set_string(d, "canvas", obs_canvas_get_name(canvas));
	obs_data_set_string(d, "old_scene", oldName.toUtf8().constData());
	obs_data_set_string(d, "new_scene", newName.toUtf8().constData());
	fiji_emit_event(event, d);
}

void CanvasDock::SetStudioMode(bool enabled)
{
	if (!settings || studioMode == enabled) {
		return;
	}
	studioMode = enabled;
	obs_data_set_bool(settings, "studio_mode", enabled);
	if (!enabled && programScene != scene) {
		// Leaving studio mode: the preview goes back to showing what is live.
		if (programScene) {
			auto program = obs_scene_get_source(programScene);
			SetEditScene(program, QString::fromUtf8(obs_source_get_name(program)));
		} else {
			SetProgramScene(obs_scene_get_source(scene), false);
		}
	}
	UpdatePreviewShowing();
	if (fiji_events_wanted()) {
		OBSDataAutoRelease d = obs_data_create();
		obs_data_set_string(d, "canvas", obs_canvas_get_name(canvas));
		obs_data_set_bool(d, "enabled", enabled);
		fiji_emit_event("studio_mode_changed", d);
	}
	previewLabel->setVisible(enabled);
	studioTransitionPanel->setVisible(enabled);
	programPanel->setVisible(enabled);
	if (studioModeButton->isChecked() != enabled) {
		studioModeButton->setChecked(enabled);
	}
}

// The preview scene is not on the canvas output in studio mode, so mark it as showing
// ourselves to keep its sources rendering.
void CanvasDock::UpdatePreviewShowing()
{
	OBSSource old = OBSGetStrongRef(previewShowing);
	obs_source_t *want = studioMode ? obs_scene_get_source(scene) : nullptr;
	if (old == want) {
		return;
	}
	if (old) {
		obs_source_dec_showing(old);
	}
	if (want) {
		obs_source_inc_showing(want);
	}
	previewShowing = OBSGetWeakRef(want);
}

void CanvasDock::SetProgramScene(obs_source_t *s, bool transition)
{
	auto oldProgram = obs_scene_get_source(programScene);
	if (s == oldProgram) {
		return;
	}
	const QString oldProgramName = QString::fromUtf8(obs_source_get_name(oldProgram));
	if (!source || obs_weak_source_references_source(source, oldProgram)) {
		obs_weak_source_release(source);
		source = obs_source_get_weak_source(s);
		if (canvas) {
			obs_canvas_set_channel(canvas, 0, s);
		}
	} else {
		auto oldSource = obs_weak_source_get_source(source);
		if (oldSource) {
			auto ost = obs_source_get_type(oldSource);
			if (ost == OBS_SOURCE_TYPE_TRANSITION) {
				auto private_settings = s ? obs_source_get_private_settings(s) : nullptr;
				obs_source_t *override_transition =
					GetTransition(obs_data_get_string(private_settings, "transition"));
				if (SwapTransition(override_transition)) {
					obs_source_release(oldSource);
					oldSource = obs_weak_source_get_source(source);
					signal_handler_t *handler = obs_source_get_signal_handler(oldSource);
					signal_handler_connect(handler, "transition_stop", transition_override_stop, this);
				}
				int duration = 0;
				if (override_transition) {
					duration = (int)obs_data_get_int(private_settings, "transition_duration");
				}
				if (duration <= 0) {
					duration = obs_frontend_get_transition_duration();
				}
				obs_data_release(private_settings);

				auto sourceA = obs_transition_get_source(oldSource, OBS_TRANSITION_SOURCE_A);
				if (sourceA != oldProgram) {
					obs_transition_set(oldSource, oldProgram);
				}
				obs_source_release(sourceA);
				if (transition) {
					obs_transition_start(oldSource, OBS_TRANSITION_MODE_AUTO, duration, s);
				} else {
					obs_transition_set(oldSource, s);
				}
			} else {
				obs_weak_source_release(source);
				source = obs_source_get_weak_source(s);
				if (canvas) {
					obs_canvas_set_channel(canvas, 0, s);
				}
			}
			obs_source_release(oldSource);
		} else {
			obs_weak_source_release(source);
			source = obs_source_get_weak_source(s);
			if (canvas) {
				obs_canvas_set_channel(canvas, 0, s);
			}
		}
	}
	programScene = obs_scene_from_source(s);
	EmitSceneEvent("switch_scene", oldProgramName, QString::fromUtf8(obs_source_get_name(s)));
}

void CanvasDock::SetEditScene(obs_source_t *s, const QString &scene_name)
{
	auto oldSource = obs_scene_get_source(scene);
	if (s == oldSource) {
		return;
	}
	auto sh = oldSource ? obs_source_get_signal_handler(oldSource) : nullptr;
	if (sh) {
		signal_handler_disconnect(sh, "item_add", SceneItemAdded, this);
		signal_handler_disconnect(sh, "reorder", SceneReordered, this);
		signal_handler_disconnect(sh, "refresh", SceneRefreshed, this);
	}
	scene = obs_scene_from_source(s);
	if (scene) {
		sh = obs_source_get_signal_handler(s);
		if (sh) {
			signal_handler_connect(sh, "item_add", SceneItemAdded, this);
			signal_handler_connect(sh, "reorder", SceneReordered, this);
			signal_handler_connect(sh, "refresh", SceneRefreshed, this);
		}
	}
	UpdatePreviewShowing();
	auto oldName = currentSceneName;
	if (!scene_name.isEmpty()) {
		currentSceneName = scene_name;
	}
	if (!scene_name.isEmpty()) {
		if (sceneList) {
			QListWidgetItem *item = sceneList->currentItem();
			if (!item || item->text() != scene_name) {
				for (int i = 0; i < sceneList->count(); i++) {
					item = sceneList->item(i);
					if (item->text() == scene_name) {
						sceneList->setCurrentRow(i);
						item->setSelected(true);
						break;
					}
				}
			}
		}
		if (sceneCombo) {
			int idx = sceneCombo->findText(scene_name);
			if (idx >= 0 && sceneCombo->currentIndex() != idx) {
				sceneCombo->setCurrentIndex(idx);
			}
		}
	}
	sourceList->GetStm()->SceneChanged();

	EmitSceneEvent("preview_scene_changed", oldName, currentSceneName);
}

void CanvasDock::SceneItemAdded(void *data, calldata_t *params)
{
	CanvasDock *window = static_cast<CanvasDock *>(data);

	obs_sceneitem_t *item = (obs_sceneitem_t *)calldata_ptr(params, "item");

	QMetaObject::invokeMethod(window, "AddSceneItem", Qt::QueuedConnection, Q_ARG(OBSSceneItem, OBSSceneItem(item)),
				  Q_ARG(bool, undoing));
}

void CanvasDock::SceneReordered(void *data, calldata_t *params)
{
	CanvasDock *window = static_cast<CanvasDock *>(data);

	obs_scene_t *scene = (obs_scene_t *)calldata_ptr(params, "scene");

	QMetaObject::invokeMethod(window, "ReorderSources", Qt::QueuedConnection, Q_ARG(OBSScene, OBSScene(scene)));
}

void CanvasDock::SceneRefreshed(void *data, calldata_t *params)
{
	CanvasDock *window = static_cast<CanvasDock *>(data);

	obs_scene_t *scene = (obs_scene_t *)calldata_ptr(params, "scene");

	QMetaObject::invokeMethod(window, "RefreshSources", Qt::QueuedConnection, Q_ARG(OBSScene, OBSScene(scene)));
}

obs_source_t *CanvasDock::GetTransition(const char *transition_name)
{
	if (!transition_name || !strlen(transition_name)) {
		return nullptr;
	}
	for (auto transition : transitions) {
		if (strcmp(transition_name, obs_source_get_name(transition)) == 0) {
			return transition;
		}
	}
	return nullptr;
}

bool CanvasDock::SwapTransition(obs_source_t *newTransition)
{
	if (!newTransition || obs_weak_source_references_source(source, newTransition)) {
		return false;
	}

	obs_transition_set_size(newTransition, canvas_width, canvas_height);

	obs_source_t *oldTransition = obs_weak_source_get_source(source);
	if (!oldTransition || obs_source_get_type(oldTransition) != OBS_SOURCE_TYPE_TRANSITION) {
		if (oldTransition) {
			obs_transition_set(newTransition, oldTransition);
			obs_source_release(oldTransition);
		}
		obs_weak_source_release(source);
		source = obs_source_get_weak_source(newTransition);
		if (canvas) {
			obs_canvas_set_channel(canvas, 0, newTransition);
		}
		obs_source_inc_showing(newTransition);
		obs_source_inc_active(newTransition);
		return true;
	}
	signal_handler_t *handler = obs_source_get_signal_handler(oldTransition);
	signal_handler_disconnect(handler, "transition_stop", transition_override_stop, this);
	obs_source_inc_showing(newTransition);
	obs_source_inc_active(newTransition);
	obs_transition_swap_begin(newTransition, oldTransition);
	obs_weak_source_release(source);
	source = obs_source_get_weak_source(newTransition);
	if (canvas) {
		obs_canvas_set_channel(canvas, 0, newTransition);
	}
	obs_transition_swap_end(newTransition, oldTransition);
	obs_source_dec_showing(oldTransition);
	obs_source_dec_active(oldTransition);
	obs_source_release(oldTransition);
	return true;
}

void CanvasDock::transition_override_stop(void *data, calldata_t *)
{
	auto dock = (CanvasDock *)data;
	QMetaObject::invokeMethod(dock, "SwitchBackToSelectedTransition", Qt::QueuedConnection);
}

QMenu *CanvasDock::CreateAddSourcePopupMenu(QWidget *parent)
{
	const char *unversioned_type;
	const char *type;
	bool foundValues = false;
	bool foundDeprecated = false;
	size_t idx = 0;

	QMenu *popup = new QMenu(QString::fromUtf8(obs_frontend_get_locale_string("Add")), parent);
	QMenu *deprecated = new QMenu(QString::fromUtf8(obs_frontend_get_locale_string("Deprecated")), popup);

	while (obs_enum_input_types2(idx++, &type, &unversioned_type)) {
		const char *name = obs_source_get_display_name(type);
		if (!name) {
			continue;
		}
		uint32_t caps = obs_get_source_output_flags(type);

		if ((caps & OBS_SOURCE_CAP_DISABLED) != 0) {
			continue;
		}

		if ((caps & OBS_SOURCE_DEPRECATED) == 0) {
			AddSourceTypeToMenu(popup, unversioned_type, name);
		} else {
			AddSourceTypeToMenu(deprecated, unversioned_type, name);
			foundDeprecated = true;
		}
		foundValues = true;
	}

	AddSourceTypeToMenu(popup, "scene", obs_frontend_get_locale_string("Basic.Scene"));
	AddSourceTypeToMenu(popup, "group", obs_frontend_get_locale_string("Group"));

	if (!foundDeprecated) {
		delete deprecated;
		deprecated = nullptr;
	}

	if (!foundValues) {
		delete popup;
		popup = nullptr;

	} else if (foundDeprecated) {
		popup->addSeparator();
		popup->addMenu(deprecated);
	}

	return popup;
}

void CanvasDock::check_descendant(obs_source_t *parent, obs_source_t *child, void *param)
{
	auto *info = (struct descendant_info *)param;
	if (parent == info->target2 || child == info->target2 || obs_weak_source_references_source(info->target, child) ||
	    obs_weak_source_references_source(info->target, parent)) {
		info->exists = true;
	}
}

bool CanvasDock::add_sources_of_type_to_menu(void *param, obs_source_t *source)
{
	QMenu *menu = static_cast<QMenu *>(param);
	auto parentMenu = qobject_cast<QMenu *>(menu->parent());
	auto a = parentMenu && !parentMenu->menuAction()->data().isNull() ? parentMenu->menuAction() : menu->menuAction();
	QObject *parent = menu->parent();
	auto pm = qobject_cast<QMenu *>(parent);
	while (pm) {
		parent = pm->parent();
		pm = qobject_cast<QMenu *>(parent);
	}
	auto t = a->data().toString();
	auto idUtf8 = t.toUtf8();
	const char *id = idUtf8.constData();
	if (strcmp(obs_source_get_unversioned_id(source), id) == 0) {
		auto name = QString::fromUtf8(obs_source_get_name(source));
		QList<QAction *> actions = menu->actions();
		QAction *after = nullptr;
		for (QAction *menuAction : actions) {
			if (menuAction->text().compare(name, Qt::CaseInsensitive) >= 0) {
				after = menuAction;
				break;
			}
		}
		auto na = new QAction(name, menu);
		connect(
			na, &QAction::triggered, parent,
			[parent, source] { QMetaObject::invokeMethod(parent, "AddSourceToScene", Q_ARG(OBSSource, source)); },
			Qt::QueuedConnection);
		menu->insertAction(after, na);
		auto cd = qobject_cast<CanvasDock *>(parent);
		if (cd) {
			struct descendant_info info = {false, cd->source, obs_scene_get_source(cd->scene)};
			obs_source_enum_full_tree(source, check_descendant, &info);
			na->setEnabled(!info.exists);
		}
		auto sd = qobject_cast<SourcesDock *>(parent);
		if (sd) {
			auto s = obs_weak_source_get_source(sd->scene);
			struct descendant_info info = {false, sd->scene, s};
			obs_source_enum_full_tree(source, check_descendant, &info);
			na->setEnabled(!info.exists);
			obs_source_release(s);
		}
	}
	return true;
}

void CanvasDock::LoadSourceTypeMenu(QMenu *menu, const char *type)
{
	menu->clear();
	if (obs_get_source_output_flags(type) & OBS_SOURCE_REQUIRES_CANVAS) {
		obs_enum_canvases(
			[](void *param, obs_canvas_t *canvas) {
				QMenu *m = (QMenu *)param;
				auto canvas_name = QString::fromUtf8(obs_canvas_get_name(canvas));
				if (canvas_name == "Components") {
					return true;
				}
				auto cm = new QMenu(canvas_name, m);
				obs_canvas_enum_scenes(canvas, add_sources_of_type_to_menu, cm);
				if (cm->actions().count() == 0) {
					delete cm;
				} else {
					m->addMenu(cm);
				}
				return true;
			},
			menu);
	} else if (strcmp(type, "scene") == 0) {
		obs_enum_scenes(add_sources_of_type_to_menu, menu);
	} else {
		obs_enum_sources(add_sources_of_type_to_menu, menu);

		auto popupItem = new QAction(QString::fromUtf8(obs_frontend_get_locale_string("New")), menu);
		popupItem->setData(QString::fromUtf8(type));
		QObject *parent = menu->parent();
		auto pm = qobject_cast<QMenu *>(parent);
		while (pm) {
			parent = pm->parent();
			pm = qobject_cast<QMenu *>(parent);
		}
		connect(
			popupItem, &QAction::triggered, parent,
			[parent] { QMetaObject::invokeMethod(parent, "AddSourceFromAction"); }, Qt::QueuedConnection);
		QList<QAction *> actions = menu->actions();
		QAction *first = actions.size() ? actions.first() : nullptr;
		menu->insertAction(first, popupItem);
		menu->insertSeparator(first);
	}
}

void CanvasDock::AddSourceToScene(OBSSource s)
{
	obs_scene_add(scene, s);
}

void CanvasDock::AddSourceTypeToMenu(QMenu *popup, const char *source_type, const char *name)
{
	QString qname = QString::fromUtf8(name);
	QAction *popupItem = new QAction(qname, popup);
	if (strcmp(source_type, "scene") == 0) {
		popupItem->setIcon(fiji::view::sceneIcon());
	} else if (strcmp(source_type, "group") == 0) {
		popupItem->setIcon(fiji::view::groupIcon());
	} else {
		popupItem->setIcon(fiji::view::sourceTypeIcon(QString::fromUtf8(source_type)));
	}
	popupItem->setData(QString::fromUtf8(source_type));
	QMenu *menu = new QMenu(popup);
	popupItem->setMenu(menu);
	QObject::connect(menu, &QMenu::aboutToShow, [menu, source_type] { LoadSourceTypeMenu(menu, source_type); });
	QList<QAction *> actions = popup->actions();
	QAction *after = nullptr;
	for (QAction *menuAction : actions) {
		if (menuAction->text().compare(name, Qt::CaseInsensitive) >= 0) {
			after = menuAction;
			break;
		}
	}
	popup->insertAction(after, popupItem);
}

bool CanvasDock::selected_items(obs_scene_t *, obs_sceneitem_t *item, void *param)
{
	std::vector<OBSSceneItem> &items = *reinterpret_cast<std::vector<OBSSceneItem> *>(param);

	if (obs_sceneitem_selected(item)) {
		items.emplace_back(item);
	} else if (obs_sceneitem_is_group(item)) {
		obs_sceneitem_group_enum_items(item, selected_items, &items);
	}
	return true;
}

void CanvasDock::ShowScenesContextMenu(QListWidgetItem *widget_item)
{
	auto menu = QMenu(this);
	auto a = menu.addAction(QString::fromUtf8(obs_frontend_get_locale_string("Basic.Main.GridMode")),
				[this](bool checked) { SetGridMode(checked); });
	a->setCheckable(true);
	a->setChecked(IsGridMode());
	menu.addAction(QString::fromUtf8(obs_frontend_get_locale_string("Add")), [this] { AddScene(); });
	if (!widget_item) {
		menu.exec(QCursor::pos());
		return;
	}
	menu.addSeparator();
	menu.addAction(QString::fromUtf8(obs_frontend_get_locale_string("Duplicate")), [this] {
		auto item = sceneList->currentItem();
		if (!item) {
			return;
		}
		AddScene(item->text());
	});
	menu.addAction(QString::fromUtf8(obs_frontend_get_locale_string("Remove")), [this] {
		auto item = sceneList->currentItem();
		if (!item) {
			return;
		}
		RemoveScene(item->text());
	});
	menu.addAction(QString::fromUtf8(obs_frontend_get_locale_string("Rename")), [this] {
		const auto item = sceneList->currentItem();
		if (!item) {
			return;
		}
		std::string name = item->text().toUtf8().constData();
		obs_source_t *source = obs_canvas_get_source_by_name(canvas, name.c_str());
		if (!source) {
			source = obs_get_source_by_name(name.c_str());
		}
		if (!source) {
			return;
		}
		obs_source_t *s = nullptr;
		do {
			obs_source_release(s);
			if (!NameDialog::AskForName(this, QString::fromUtf8(obs_module_text("SceneName")), name)) {
				break;
			}
			s = obs_canvas_get_source_by_name(canvas, name.c_str());
			if (!s) {
				s = obs_get_source_by_name(name.c_str());
			}
			if (s) {
				continue;
			}
			obs_source_set_name(source, name.c_str());
		} while (s);
		obs_source_release(source);
	});
	auto orderMenu = menu.addMenu(QString::fromUtf8(obs_frontend_get_locale_string("Basic.MainMenu.Edit.Order")));
	orderMenu->addAction(QString::fromUtf8(obs_frontend_get_locale_string("Basic.MainMenu.Edit.Order.MoveUp")),
			     [this] { ChangeSceneIndex(true, -1, 0); });
	orderMenu->addAction(QString::fromUtf8(obs_frontend_get_locale_string("Basic.MainMenu.Edit.Order.MoveDown")),
			     [this] { ChangeSceneIndex(true, 1, sceneList->count() - 1); });
	orderMenu->addAction(QString::fromUtf8(obs_frontend_get_locale_string("Basic.MainMenu.Edit.Order.MoveToTop")),
			     [this] { ChangeSceneIndex(false, 0, 0); });
	orderMenu->addAction(QString::fromUtf8(obs_frontend_get_locale_string("Basic.MainMenu.Edit.Order.MoveToBottom")),
			     [this] { ChangeSceneIndex(false, 1, sceneList->count() - 1); });

	menu.addAction(QString::fromUtf8(obs_frontend_get_locale_string("Screenshot.Scene")), [this] {
		auto item = sceneList->currentItem();
		if (!item) {
			return;
		}
		auto s = obs_canvas_get_source_by_name(canvas, item->text().toUtf8().constData());
		if (s) {
			obs_frontend_take_source_screenshot(s);
			obs_source_release(s);
		}
	});
	menu.addAction(QString::fromUtf8(obs_frontend_get_locale_string("Filters")), [this] {
		auto item = sceneList->currentItem();
		if (!item) {
			return;
		}
		auto s = obs_canvas_get_source_by_name(canvas, item->text().toUtf8().constData());
		if (s) {
			obs_frontend_open_source_filters(s);
			obs_source_release(s);
		}
	});

	auto tom = menu.addMenu(QString::fromUtf8(obs_frontend_get_locale_string("TransitionOverride")));
	std::string scene_name = widget_item->text().toUtf8().constData();
	OBSSourceAutoRelease scene_source = obs_canvas_get_source_by_name(canvas, scene_name.c_str());
	OBSDataAutoRelease private_settings = obs_source_get_private_settings(scene_source);
	obs_data_set_default_int(private_settings, "transition_duration", 300);
	const char *curTransition = obs_data_get_string(private_settings, "transition");
	int curDuration = (int)obs_data_get_int(private_settings, "transition_duration");

	QSpinBox *duration = new FocusScrollSpinBox(tom);
	duration->setMinimum(50);
	duration->setSuffix(" ms");
	duration->setMaximum(20000);
	duration->setSingleStep(50);
	duration->setValue(curDuration);

	connect(duration, (void (QSpinBox::*)(int))&QSpinBox::valueChanged, [this, scene_name](int dur) {
		OBSSourceAutoRelease source = obs_canvas_get_source_by_name(canvas, scene_name.c_str());
		OBSDataAutoRelease ps = obs_source_get_private_settings(source);

		obs_data_set_int(ps, "transition_duration", dur);
	});

	auto action = tom->addAction(QString::fromUtf8(obs_frontend_get_locale_string("None")));
	action->setCheckable(true);
	action->setChecked(!curTransition || !strlen(curTransition));
	connect(action, &QAction::triggered, [this, scene_name] {
		OBSSourceAutoRelease source = obs_canvas_get_source_by_name(canvas, scene_name.c_str());
		OBSDataAutoRelease ps = obs_source_get_private_settings(source);
		obs_data_set_string(ps, "transition", "");
	});

	for (auto t : transitions) {
		const char *name = obs_source_get_name(t);
		bool match = (name && curTransition && strcmp(name, curTransition) == 0);

		if (!name || !*name) {
			name = obs_frontend_get_locale_string("None");
		}

		auto a2 = tom->addAction(QString::fromUtf8(name));
		a2->setCheckable(true);
		a2->setChecked(match);
		connect(a2, &QAction::triggered, [this, scene_name, a2] {
			OBSSourceAutoRelease source = obs_canvas_get_source_by_name(canvas, scene_name.c_str());
			OBSDataAutoRelease ps = obs_source_get_private_settings(source);
			obs_data_set_string(ps, "transition", a2->text().toUtf8().constData());
		});
	}

	QWidgetAction *durationAction = new QWidgetAction(tom);
	durationAction->setDefaultWidget(duration);

	tom->addSeparator();
	tom->addAction(durationAction);

	auto linkedScenesMenu = menu.addMenu(QString::fromUtf8(obs_module_text("LinkedScenes")));
	connect(linkedScenesMenu, &QMenu::aboutToShow, [linkedScenesMenu, this] {
		linkedScenesMenu->clear();
		struct obs_frontend_source_list scenes = {};
		obs_frontend_get_scenes(&scenes);
		for (size_t i = 0; i < scenes.sources.num; i++) {
			obs_source_t *src = scenes.sources.array[i];
			obs_data_t *settings = obs_source_get_settings(src);

			auto name = QString::fromUtf8(obs_source_get_name(src));
			auto *checkBox = new QCheckBox(name, linkedScenesMenu);
#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
			connect(checkBox, &QCheckBox::checkStateChanged, [this, src, checkBox] {
#else
				connect(checkBox, &QCheckBox::stateChanged, [this, src, checkBox] {
#endif
				SetLinkedScene(src, checkBox->isChecked() ? sceneList->currentItem()->text() : "");
			});
			auto *checkableAction = new QWidgetAction(linkedScenesMenu);
			checkableAction->setDefaultWidget(checkBox);
			linkedScenesMenu->addAction(checkableAction);

			auto c = obs_data_get_array(settings, "canvas");
			if (c) {
				const auto count = obs_data_array_count(c);

				for (size_t j = 0; j < count; j++) {
					auto item = obs_data_array_item(c, j);
					if (!item)
						continue;
					if (strcmp(obs_data_get_string(item, "name"), obs_canvas_get_name(canvas)) == 0) {
						auto sn = QString::fromUtf8(obs_data_get_string(item, "scene"));
						if (sn == sceneList->currentItem()->text()) {
							checkBox->setChecked(true);
						}
					} else if (strcmp(obs_data_get_string(item, "name"), "") == 0 &&
						   obs_data_get_int(item, "width") == canvas_width &&
						   obs_data_get_int(item, "height") == canvas_height) {
						obs_data_set_string(item, "name", obs_canvas_get_name(canvas));
						auto sn = QString::fromUtf8(obs_data_get_string(item, "scene"));
						if (sn == sceneList->currentItem()->text()) {
							checkBox->setChecked(true);
						}
					}
					obs_data_release(item);
				}

				obs_data_array_release(c);
			}

			obs_data_release(settings);
		}
		obs_frontend_source_list_free(&scenes);
	});

	menu.addAction(QString::fromUtf8(obs_module_text("OnMainCanvas")), [this] {
		auto item = sceneList->currentItem();
		if (!item) {
			return;
		}
		auto s = obs_canvas_get_source_by_name(canvas, item->text().toUtf8().constData());
		if (!s) {
			return;
		}

		if (obs_frontend_preview_program_mode_active()) {
			obs_frontend_set_current_preview_scene(s);
		} else {
			obs_frontend_set_current_scene(s);
		}
		obs_source_release(s);
	});

	a = menu.addAction(QString::fromUtf8(obs_frontend_get_locale_string("ShowInMultiview")), [this, scene_name](bool checked) {
		OBSSourceAutoRelease source = obs_canvas_get_source_by_name(canvas, scene_name.c_str());
		OBSDataAutoRelease ps = obs_source_get_private_settings(source);
		obs_data_set_bool(ps, "show_in_multiview", checked);
	});
	a->setCheckable(true);
	obs_data_set_default_bool(private_settings, "show_in_multiview", true);
	a->setChecked(obs_data_get_bool(private_settings, "show_in_multiview"));
	menu.exec(QCursor::pos());
}

void CanvasDock::SetGridMode(bool checked)
{
	if (checked) {
		sceneList->setResizeMode(QListView::Adjust);
		sceneList->setViewMode(QListView::IconMode);
		sceneList->setUniformItemSizes(true);
		sceneList->setStyleSheet("*{padding: 0; margin: 0;}");
	} else {
		sceneList->setViewMode(QListView::ListMode);
		sceneList->setResizeMode(QListView::Fixed);
		sceneList->setStyleSheet("");
	}
}

bool CanvasDock::IsGridMode()
{
	return sceneList->viewMode() == QListView::IconMode;
}

void CanvasDock::SetLinkedScene(obs_source_t *scene_, const QString &linkedScene)
{
	auto ss = obs_source_get_settings(scene_);
	auto c = obs_data_get_array(ss, "canvas");

	auto count = obs_data_array_count(c);
	obs_data_t *found = nullptr;
	for (size_t i = 0; i < count; i++) {
		auto item = obs_data_array_item(c, i);
		if (!item) {
			continue;
		}
		if (strcmp(obs_data_get_string(item, "name"), obs_canvas_get_name(canvas)) == 0) {
			found = item;
			if (linkedScene.isEmpty()) {
				obs_data_array_erase(c, i);
			}
			break;
		} else if (strcmp(obs_data_get_string(item, "name"), "") == 0 && obs_data_get_int(item, "width") == canvas_width &&
			   obs_data_get_int(item, "height") == canvas_height) {
			obs_data_set_string(item, "name", obs_canvas_get_name(canvas));
			found = item;
			if (linkedScene.isEmpty()) {
				obs_data_array_erase(c, i);
			}
			break;
		}
		obs_data_release(item);
	}
	if (!linkedScene.isEmpty()) {
		if (!found) {
			if (!c) {
				c = obs_data_array_create();
				obs_data_set_array(ss, "canvas", c);
			}
			found = obs_data_create();
			obs_data_set_string(found, "name", obs_canvas_get_name(canvas));
			obs_data_set_int(found, "width", canvas_width);
			obs_data_set_int(found, "height", canvas_height);
			obs_data_array_push_back(c, found);
		}
		obs_data_set_string(found, "scene", linkedScene.toUtf8().constData());
	}
	obs_data_release(ss);
	obs_data_release(found);
	obs_data_array_release(c);

	for (int row = 0; row < sceneList->count(); row++) {
		auto item = sceneList->item(row);
		item->setIcon(QIcon(":/fiji/media/unlinked.svg"));
	}
	UpdateLinkedScenes();
}

void CanvasDock::ShowSourcesContextMenu(obs_sceneitem_t *item)
{
	auto menu = QMenu(this);
	menu.addMenu(CreateAddSourcePopupMenu(this));
	AddGroupMenuItems(sourceList, &menu);
	AddCopyPasteMenuItems(&menu, item, scene);
	if (item) {
		AddSceneItemMenuItems(&menu, item);
	}
	menu.exec(QCursor::pos());
}

void CanvasDock::AddSceneItemMenuItems(QMenu *popup, OBSSceneItem sceneItem)
{
	QObject *parent = popup->parent();
	auto pm = qobject_cast<QMenu *>(parent);
	while (pm) {
		parent = pm->parent();
		pm = qobject_cast<QMenu *>(parent);
	}
	popup->addAction(QString::fromUtf8(obs_frontend_get_locale_string("Rename")), [parent, sceneItem] {
		obs_source_t *item_source = obs_source_get_ref(obs_sceneitem_get_source(sceneItem));
		if (!item_source) {
			return;
		}
		obs_canvas_t *canvas = obs_source_get_canvas(item_source);
		std::string name = obs_source_get_name(item_source);
		obs_source_t *s = nullptr;
		do {
			obs_source_release(s);
			if (!NameDialog::AskForName(qobject_cast<QWidget *>(parent),
						    QString::fromUtf8(obs_module_text("SourceName")), name)) {
				break;
			}
			s = canvas ? obs_canvas_get_source_by_name(canvas, name.c_str()) : obs_get_source_by_name(name.c_str());
			if (s) {
				continue;
			}
			obs_source_set_name(item_source, name.c_str());
		} while (s);
		obs_source_release(item_source);
	});
	popup->addAction(
		//removeButton->icon(),
		QString::fromUtf8(obs_frontend_get_locale_string("Remove")), parent, [sceneItem] {
			auto scene = obs_sceneitem_get_scene(sceneItem);
			if (!scene) {
				return;
			}
			QMessageBox mb(QMessageBox::Question,
				       QString::fromUtf8(obs_frontend_get_locale_string("ConfirmRemove.Title")),
				       QString::fromUtf8(obs_frontend_get_locale_string("ConfirmRemove.Text"))
					       .arg(QString::fromUtf8(obs_source_get_name(obs_sceneitem_get_source(sceneItem)))),
				       QMessageBox::StandardButtons(QMessageBox::Yes | QMessageBox::No));
			mb.setDefaultButton(QMessageBox::NoButton);
			if (mb.exec() == QMessageBox::Yes) {
				std::string undo_json = backup_scene(scene);
				obs_sceneitem_remove(sceneItem);
				std::string redo_json = backup_scene(scene);
				auto undoName =
					QString::fromUtf8(obs_frontend_get_locale_string("Undo.Delete"))
						.arg(QString::fromUtf8(obs_source_get_name(obs_sceneitem_get_source(sceneItem))));
				obs_frontend_add_undo_redo_action(undoName.toUtf8().constData(), undo_redo_scene, undo_redo_scene,
								  undo_json.c_str(), redo_json.c_str(), false);
			}
		});

	popup->addSeparator();
	auto orderMenu = popup->addMenu(QString::fromUtf8(obs_frontend_get_locale_string("Basic.MainMenu.Edit.Order")));
	orderMenu->addAction(
		QString::fromUtf8(obs_frontend_get_locale_string("Basic.MainMenu.Edit.Order.MoveUp")), parent, [sceneItem] {
			if (!sceneItem) {
				return;
			}
			auto scene = obs_sceneitem_get_scene(sceneItem);
			if (!scene) {
				return;
			}
			std::string undo_json = backup_scene(scene);
			obs_sceneitem_set_order(sceneItem, OBS_ORDER_MOVE_UP);
			std::string redo_json = backup_scene(scene);
			auto undoName = QString::fromUtf8(obs_frontend_get_locale_string("Undo.MoveUp"))
						.arg(QString::fromUtf8(obs_source_get_name(obs_sceneitem_get_source(sceneItem))),
						     QString::fromUtf8(obs_source_get_name(obs_scene_get_source(scene))));
			obs_frontend_add_undo_redo_action(undoName.toUtf8().constData(), undo_redo_scene, undo_redo_scene,
							  undo_json.c_str(), redo_json.c_str(), false);
		});
	orderMenu->addAction(
		QString::fromUtf8(obs_frontend_get_locale_string("Basic.MainMenu.Edit.Order.MoveDown")), parent, [sceneItem] {
			if (!sceneItem) {
				return;
			}
			auto scene = obs_sceneitem_get_scene(sceneItem);
			if (!scene) {
				return;
			}
			std::string undo_json = backup_scene(scene);
			obs_sceneitem_set_order(sceneItem, OBS_ORDER_MOVE_DOWN);
			std::string redo_json = backup_scene(scene);
			auto undoName = QString::fromUtf8(obs_frontend_get_locale_string("Undo.MoveDown"))
						.arg(QString::fromUtf8(obs_source_get_name(obs_sceneitem_get_source(sceneItem))),
						     QString::fromUtf8(obs_source_get_name(obs_scene_get_source(scene))));
			obs_frontend_add_undo_redo_action(undoName.toUtf8().constData(), undo_redo_scene, undo_redo_scene,
							  undo_json.c_str(), redo_json.c_str(), false);
		});
	orderMenu->addSeparator();
	orderMenu->addAction(
		QString::fromUtf8(obs_frontend_get_locale_string("Basic.MainMenu.Edit.Order.MoveToTop")), parent, [sceneItem] {
			if (!sceneItem) {
				return;
			}
			auto scene = obs_sceneitem_get_scene(sceneItem);
			if (!scene) {
				return;
			}
			std::string undo_json = backup_scene(scene);
			obs_sceneitem_set_order(sceneItem, OBS_ORDER_MOVE_TOP);
			std::string redo_json = backup_scene(scene);
			auto undoName = QString::fromUtf8(obs_frontend_get_locale_string("Undo.MoveToTop"))
						.arg(QString::fromUtf8(obs_source_get_name(obs_sceneitem_get_source(sceneItem))),
						     QString::fromUtf8(obs_source_get_name(obs_scene_get_source(scene))));
			obs_frontend_add_undo_redo_action(undoName.toUtf8().constData(), undo_redo_scene, undo_redo_scene,
							  undo_json.c_str(), redo_json.c_str(), false);
		});
	orderMenu->addAction(
		QString::fromUtf8(obs_frontend_get_locale_string("Basic.MainMenu.Edit.Order.MoveToBottom")), parent, [sceneItem] {
			if (!sceneItem) {
				return;
			}
			auto scene = obs_sceneitem_get_scene(sceneItem);
			if (!scene) {
				return;
			}
			std::string undo_json = backup_scene(scene);
			obs_sceneitem_set_order(sceneItem, OBS_ORDER_MOVE_BOTTOM);
			std::string redo_json = backup_scene(scene);
			auto undoName = QString::fromUtf8(obs_frontend_get_locale_string("Undo.MoveToBottom"))
						.arg(QString::fromUtf8(obs_source_get_name(obs_sceneitem_get_source(sceneItem))),
						     QString::fromUtf8(obs_source_get_name(obs_scene_get_source(scene))));
			obs_frontend_add_undo_redo_action(undoName.toUtf8().constData(), undo_redo_scene, undo_redo_scene,
							  undo_json.c_str(), redo_json.c_str(), false);
		});

	auto transformMenu = popup->addMenu(QString::fromUtf8(obs_frontend_get_locale_string("Basic.MainMenu.Edit.Transform")));
	transformMenu->addAction(
		QString::fromUtf8(obs_frontend_get_locale_string("Basic.MainMenu.Edit.Transform.EditTransform")), [sceneItem] {
			const auto mainDialog = static_cast<QMainWindow *>(obs_frontend_get_main_window());
			if (!mainDialog) {
				return;
			}
			auto transformDialog = mainDialog->findChild<QDialog *>("OBSBasicTransform");
			if (!transformDialog) {
				// make sure there is an item selected on the main canvas before starting the transform dialog
				const auto currentScene = obs_frontend_preview_program_mode_active()
								  ? obs_frontend_get_current_preview_scene()
								  : obs_frontend_get_current_scene();
				auto selected = fiji::obs::CanvasEditor::selectedItem(obs_scene_from_source(currentScene));
				if (!selected) {
					obs_scene_enum_items(
						obs_scene_from_source(currentScene),
						[](obs_scene_t *, obs_sceneitem_t *item, void *) {
							obs_sceneitem_select(item, true);
							return false;
						},
						nullptr);
				}
				obs_source_release(currentScene);
				QMetaObject::invokeMethod(mainDialog, "on_actionEditTransform_triggered");
				transformDialog = mainDialog->findChild<QDialog *>("OBSBasicTransform");
			}
			if (!transformDialog) {
				return;
			}
			QMetaObject::invokeMethod(transformDialog,
						  obs_get_version() >= MAKE_SEMANTIC_VERSION(32, 1, 0) ? "setItemQt" : "SetItemQt",
						  Q_ARG(OBSSceneItem, OBSSceneItem(sceneItem)));
		});
	transformMenu->addAction(
		QString::fromUtf8(obs_frontend_get_locale_string("Basic.MainMenu.Edit.Transform.ResetTransform")), parent,
		[sceneItem] {
			if (!sceneItem) {
				return;
			}
			auto scene = obs_sceneitem_get_scene(sceneItem);
			if (!scene) {
				return;
			}
			OBSDataAutoRelease wrapper = obs_scene_save_transform_states(scene, false);
			obs_sceneitem_defer_update_begin(sceneItem);
			obs_sceneitem_set_alignment(sceneItem, OBS_ALIGN_LEFT | OBS_ALIGN_TOP);
			obs_sceneitem_set_bounds_type(sceneItem, OBS_BOUNDS_NONE);
			vec2 scale;
			scale.x = 1.0f;
			scale.y = 1.0f;
			obs_sceneitem_set_scale(sceneItem, &scale);
			vec2 pos;
			pos.x = 0.0f;
			pos.y = 0.0f;
			obs_sceneitem_set_pos(sceneItem, &pos);
			obs_sceneitem_crop crop = {0, 0, 0, 0};
			obs_sceneitem_set_crop(sceneItem, &crop);
			obs_sceneitem_set_rot(sceneItem, 0.0f);
			obs_sceneitem_defer_update_end(sceneItem);
			OBSDataAutoRelease rwrapper = obs_scene_save_transform_states(scene, false);
			auto undoName = QString::fromUtf8(obs_frontend_get_locale_string("Undo.Transform.Reset"))
						.arg(QString::fromUtf8(obs_source_get_name(obs_scene_get_source(scene))));
			obs_frontend_add_undo_redo_action(
				undoName.toUtf8().constData(), [](const char *data) { obs_scene_load_transform_states(data); },
				[](const char *data) { obs_scene_load_transform_states(data); }, obs_data_get_json(wrapper),
				obs_data_get_json(rwrapper), false);
		});
	transformMenu->addSeparator();
	transformMenu->addAction(
		QString::fromUtf8(obs_frontend_get_locale_string("Basic.MainMenu.Edit.Transform.Rotate90CW")), parent, [sceneItem] {
			auto scene = obs_sceneitem_get_scene(sceneItem);
			OBSDataAutoRelease wrapper = obs_scene_save_transform_states(scene, false);
						fiji::obs::CanvasEditor::rotateSelected(scene, 90.0f);
			OBSDataAutoRelease rwrapper = obs_scene_save_transform_states(scene, false);
			auto undoName = QString::fromUtf8(obs_frontend_get_locale_string("Undo.Transform.Rotate"))
						.arg(QString::fromUtf8(obs_source_get_name(obs_scene_get_source(scene))));
			obs_frontend_add_undo_redo_action(
				undoName.toUtf8().constData(), [](const char *data) { obs_scene_load_transform_states(data); },
				[](const char *data) { obs_scene_load_transform_states(data); }, obs_data_get_json(wrapper),
				obs_data_get_json(rwrapper), false);
		});
	transformMenu->addAction(
		QString::fromUtf8(obs_frontend_get_locale_string("Basic.MainMenu.Edit.Transform.Rotate90CCW")), parent,
		[sceneItem] {
			auto scene = obs_sceneitem_get_scene(sceneItem);
			OBSDataAutoRelease wrapper = obs_scene_save_transform_states(scene, false);
						fiji::obs::CanvasEditor::rotateSelected(scene, -90.0f);
			OBSDataAutoRelease rwrapper = obs_scene_save_transform_states(scene, false);
			auto undoName = QString::fromUtf8(obs_frontend_get_locale_string("Undo.Transform.Rotate"))
						.arg(QString::fromUtf8(obs_source_get_name(obs_scene_get_source(scene))));
			obs_frontend_add_undo_redo_action(
				undoName.toUtf8().constData(), [](const char *data) { obs_scene_load_transform_states(data); },
				[](const char *data) { obs_scene_load_transform_states(data); }, obs_data_get_json(wrapper),
				obs_data_get_json(rwrapper), false);
		});
	transformMenu->addAction(
		QString::fromUtf8(obs_frontend_get_locale_string("Basic.MainMenu.Edit.Transform.Rotate180")), parent, [sceneItem] {
			auto scene = obs_sceneitem_get_scene(sceneItem);
			OBSDataAutoRelease wrapper = obs_scene_save_transform_states(scene, false);
						fiji::obs::CanvasEditor::rotateSelected(scene, 180.0f);
			OBSDataAutoRelease rwrapper = obs_scene_save_transform_states(scene, false);
			auto undoName = QString::fromUtf8(obs_frontend_get_locale_string("Undo.Transform.Rotate"))
						.arg(QString::fromUtf8(obs_source_get_name(obs_scene_get_source(scene))));
			obs_frontend_add_undo_redo_action(
				undoName.toUtf8().constData(), [](const char *data) { obs_scene_load_transform_states(data); },
				[](const char *data) { obs_scene_load_transform_states(data); }, obs_data_get_json(wrapper),
				obs_data_get_json(rwrapper), false);
		});
	transformMenu->addSeparator();
	transformMenu->addAction(
		QString::fromUtf8(obs_frontend_get_locale_string("Basic.MainMenu.Edit.Transform.FlipHorizontal")), parent,
		[sceneItem] {
			auto scene = obs_sceneitem_get_scene(sceneItem);
			OBSDataAutoRelease wrapper = obs_scene_save_transform_states(scene, false);
			fiji::obs::CanvasEditor::scaleSelected(scene, -1.0f, 1.0f);
			OBSDataAutoRelease rwrapper = obs_scene_save_transform_states(scene, false);
			auto undoName = QString::fromUtf8(obs_frontend_get_locale_string("Undo.Transform.HFlip"))
						.arg(QString::fromUtf8(obs_source_get_name(obs_scene_get_source(scene))));
			obs_frontend_add_undo_redo_action(
				undoName.toUtf8().constData(), [](const char *data) { obs_scene_load_transform_states(data); },
				[](const char *data) { obs_scene_load_transform_states(data); }, obs_data_get_json(wrapper),
				obs_data_get_json(rwrapper), false);
		});
	transformMenu->addAction(
		QString::fromUtf8(obs_frontend_get_locale_string("Basic.MainMenu.Edit.Transform.FlipVertical")), parent,
		[sceneItem] {
			auto scene = obs_sceneitem_get_scene(sceneItem);
			OBSDataAutoRelease wrapper = obs_scene_save_transform_states(scene, false);
			fiji::obs::CanvasEditor::scaleSelected(scene, 1.0f, -1.0f);
			OBSDataAutoRelease rwrapper = obs_scene_save_transform_states(scene, false);
			auto undoName = QString::fromUtf8(obs_frontend_get_locale_string("Undo.Transform.VFlip"))
						.arg(QString::fromUtf8(obs_source_get_name(obs_scene_get_source(scene))));
			obs_frontend_add_undo_redo_action(
				undoName.toUtf8().constData(), [](const char *data) { obs_scene_load_transform_states(data); },
				[](const char *data) { obs_scene_load_transform_states(data); }, obs_data_get_json(wrapper),
				obs_data_get_json(rwrapper), false);
		});
	transformMenu->addSeparator();
	transformMenu->addAction(
		QString::fromUtf8(obs_frontend_get_locale_string("Basic.MainMenu.Edit.Transform.FitToScreen")), parent,
		[sceneItem] {
			auto scene = obs_sceneitem_get_scene(sceneItem);
			OBSDataAutoRelease wrapper = obs_scene_save_transform_states(scene, false);
			fiji::obs::CanvasEditor::fitSelected(scene, false);
			OBSDataAutoRelease rwrapper = obs_scene_save_transform_states(scene, false);
			auto undoName = QString::fromUtf8(obs_frontend_get_locale_string("Undo.Transform.FitToScreen"))
						.arg(QString::fromUtf8(obs_source_get_name(obs_scene_get_source(scene))));
			obs_frontend_add_undo_redo_action(
				undoName.toUtf8().constData(), [](const char *data) { obs_scene_load_transform_states(data); },
				[](const char *data) { obs_scene_load_transform_states(data); }, obs_data_get_json(wrapper),
				obs_data_get_json(rwrapper), false);
		});
	transformMenu->addAction(
		QString::fromUtf8(obs_frontend_get_locale_string("Basic.MainMenu.Edit.Transform.StretchToScreen")), parent,
		[sceneItem] {
			auto scene = obs_sceneitem_get_scene(sceneItem);
			OBSDataAutoRelease wrapper = obs_scene_save_transform_states(scene, false);
			fiji::obs::CanvasEditor::fitSelected(scene, true);
			OBSDataAutoRelease rwrapper = obs_scene_save_transform_states(scene, false);
			auto undoName = QString::fromUtf8(obs_frontend_get_locale_string("Undo.Transform.StretchToScreen"))
						.arg(QString::fromUtf8(obs_source_get_name(obs_scene_get_source(scene))));
			obs_frontend_add_undo_redo_action(
				undoName.toUtf8().constData(), [](const char *data) { obs_scene_load_transform_states(data); },
				[](const char *data) { obs_scene_load_transform_states(data); }, obs_data_get_json(wrapper),
				obs_data_get_json(rwrapper), false);
		});
	transformMenu->addAction(
		QString::fromUtf8(obs_frontend_get_locale_string("Basic.MainMenu.Edit.Transform.CenterToScreen")), parent,
		[sceneItem] {
			auto scene = obs_sceneitem_get_scene(sceneItem);
			OBSDataAutoRelease wrapper = obs_scene_save_transform_states(scene, false);
			fiji::obs::CanvasEditor::centerSelected(CenterType::Scene, scene);
			OBSDataAutoRelease rwrapper = obs_scene_save_transform_states(scene, false);
			auto undoName = QString::fromUtf8(obs_frontend_get_locale_string("Undo.Transform.Center"))
						.arg(QString::fromUtf8(obs_source_get_name(obs_scene_get_source(scene))));
			obs_frontend_add_undo_redo_action(
				undoName.toUtf8().constData(), [](const char *data) { obs_scene_load_transform_states(data); },
				[](const char *data) { obs_scene_load_transform_states(data); }, obs_data_get_json(wrapper),
				obs_data_get_json(rwrapper), false);
		});
	transformMenu->addAction(
		QString::fromUtf8(obs_frontend_get_locale_string("Basic.MainMenu.Edit.Transform.VerticalCenter")), parent,
		[sceneItem] {
			auto scene = obs_sceneitem_get_scene(sceneItem);
			OBSDataAutoRelease wrapper = obs_scene_save_transform_states(scene, false);
			fiji::obs::CanvasEditor::centerSelected(CenterType::Vertical, scene);
			OBSDataAutoRelease rwrapper = obs_scene_save_transform_states(scene, false);
			auto undoName = QString::fromUtf8(obs_frontend_get_locale_string("Undo.Transform.VCenter"))
						.arg(QString::fromUtf8(obs_source_get_name(obs_scene_get_source(scene))));
			obs_frontend_add_undo_redo_action(
				undoName.toUtf8().constData(), [](const char *data) { obs_scene_load_transform_states(data); },
				[](const char *data) { obs_scene_load_transform_states(data); }, obs_data_get_json(wrapper),
				obs_data_get_json(rwrapper), false);
		});
	transformMenu->addAction(
		QString::fromUtf8(obs_frontend_get_locale_string("Basic.MainMenu.Edit.Transform.HorizontalCenter")), parent,
		[sceneItem] {
			auto scene = obs_sceneitem_get_scene(sceneItem);
			OBSDataAutoRelease wrapper = obs_scene_save_transform_states(scene, false);
			fiji::obs::CanvasEditor::centerSelected(CenterType::Horizontal, scene);
			OBSDataAutoRelease rwrapper = obs_scene_save_transform_states(scene, false);
			auto undoName = QString::fromUtf8(obs_frontend_get_locale_string("Undo.Transform.HCenter"))
						.arg(QString::fromUtf8(obs_source_get_name(obs_scene_get_source(scene))));
			obs_frontend_add_undo_redo_action(
				undoName.toUtf8().constData(), [](const char *data) { obs_scene_load_transform_states(data); },
				[](const char *data) { obs_scene_load_transform_states(data); }, obs_data_get_json(wrapper),
				obs_data_get_json(rwrapper), false);
		});

	popup->addSeparator();

	obs_scale_type scaleFilter = obs_sceneitem_get_scale_filter(sceneItem);
	auto scaleMenu = popup->addMenu(QString::fromUtf8(obs_frontend_get_locale_string("ScaleFiltering")));
	auto a = scaleMenu->addAction(QString::fromUtf8(obs_frontend_get_locale_string("Disable")), parent,
				      [sceneItem] { obs_sceneitem_set_scale_filter(sceneItem, OBS_SCALE_DISABLE); });
	a->setCheckable(true);
	a->setChecked(scaleFilter == OBS_SCALE_DISABLE);
	a = scaleMenu->addAction(QString::fromUtf8(obs_frontend_get_locale_string("ScaleFiltering.Point")), parent,
				 [sceneItem] { obs_sceneitem_set_scale_filter(sceneItem, OBS_SCALE_POINT); });
	a->setCheckable(true);
	a->setChecked(scaleFilter == OBS_SCALE_POINT);
	a = scaleMenu->addAction(QString::fromUtf8(obs_frontend_get_locale_string("ScaleFiltering.Bilinear")), parent,
				 [sceneItem] { obs_sceneitem_set_scale_filter(sceneItem, OBS_SCALE_BILINEAR); });
	a->setCheckable(true);
	a->setChecked(scaleFilter == OBS_SCALE_BILINEAR);
	a = scaleMenu->addAction(QString::fromUtf8(obs_frontend_get_locale_string("ScaleFiltering.Bicubic")), parent,
				 [sceneItem] { obs_sceneitem_set_scale_filter(sceneItem, OBS_SCALE_BICUBIC); });
	a->setCheckable(true);
	a->setChecked(scaleFilter == OBS_SCALE_BICUBIC);
	a = scaleMenu->addAction(QString::fromUtf8(obs_frontend_get_locale_string("ScaleFiltering.Lanczos")), parent,
				 [sceneItem] { obs_sceneitem_set_scale_filter(sceneItem, OBS_SCALE_LANCZOS); });
	a->setCheckable(true);
	a->setChecked(scaleFilter == OBS_SCALE_LANCZOS);
	a = scaleMenu->addAction(QString::fromUtf8(obs_frontend_get_locale_string("ScaleFiltering.Area")), parent,
				 [sceneItem] { obs_sceneitem_set_scale_filter(sceneItem, OBS_SCALE_AREA); });
	a->setCheckable(true);
	a->setChecked(scaleFilter == OBS_SCALE_AREA);

	auto blendingMode = obs_sceneitem_get_blending_mode(sceneItem);
	auto blendingMenu = popup->addMenu(QString::fromUtf8(obs_frontend_get_locale_string("BlendingMode")));

	std::map<enum obs_blending_type, const char *> blendingModes = {
		{OBS_BLEND_NORMAL, "BlendingMode.Normal"},     {OBS_BLEND_ADDITIVE, "BlendingMode.Additive"},
		{OBS_BLEND_SUBTRACT, "BlendingMode.Subtract"}, {OBS_BLEND_SCREEN, "BlendingMode.Screen"},
		{OBS_BLEND_MULTIPLY, "BlendingMode.Multiply"}, {OBS_BLEND_LIGHTEN, "BlendingMode.Lighten"},
		{OBS_BLEND_DARKEN, "BlendingMode.Darken"}};

	for (int i = OBS_BLEND_NORMAL; i <= OBS_BLEND_DARKEN; i++) {
		a = blendingMenu->addAction(
			QString::fromUtf8(obs_frontend_get_locale_string(blendingModes[(enum obs_blending_type)i])), parent,
			[sceneItem, i] {
				if (!sceneItem) {
					return;
				}
				auto scene = obs_sceneitem_get_scene(sceneItem);
				if (!scene) {
					return;
				}
				std::string undo_json = backup_scene(scene);
				obs_sceneitem_set_blending_mode(sceneItem, (enum obs_blending_type)i);
				std::string redo_json = backup_scene(scene);
				auto undoName =
					QString::fromUtf8(obs_frontend_get_locale_string("Undo.BlendingMode"))
						.arg(QString::fromUtf8(obs_source_get_name(obs_sceneitem_get_source(sceneItem))));
				obs_frontend_add_undo_redo_action(undoName.toUtf8().constData(), undo_redo_scene, undo_redo_scene,
								  undo_json.c_str(), redo_json.c_str(), false);
			});
		a->setCheckable(true);
		a->setChecked(blendingMode == i);
	}

	auto blendingMethod = obs_sceneitem_get_blending_method(sceneItem);
	blendingMenu = popup->addMenu(QString::fromUtf8(obs_frontend_get_locale_string("BlendingMethod")));

	a = blendingMenu->addAction(QString::fromUtf8(obs_frontend_get_locale_string("BlendingMethod.Default")), [sceneItem]() {
		if (!sceneItem) {
			return;
		}
		auto scene = obs_sceneitem_get_scene(sceneItem);
		if (!scene) {
			return;
		}
		std::string undo_json = backup_scene(scene);
		obs_sceneitem_set_blending_method(sceneItem, OBS_BLEND_METHOD_DEFAULT);
		std::string redo_json = backup_scene(scene);
		auto undoName = QString::fromUtf8(obs_frontend_get_locale_string("Undo.BlendingMethod"))
					.arg(QString::fromUtf8(obs_source_get_name(obs_sceneitem_get_source(sceneItem))));
		obs_frontend_add_undo_redo_action(undoName.toUtf8().constData(), undo_redo_scene, undo_redo_scene,
						  undo_json.c_str(), redo_json.c_str(), false);
	});
	a->setCheckable(true);
	a->setChecked(blendingMethod == OBS_BLEND_METHOD_DEFAULT);

	a = blendingMenu->addAction(QString::fromUtf8(obs_frontend_get_locale_string("BlendingMethod.SrgbOff")), [sceneItem]() {
		if (!sceneItem) {
			return;
		}
		auto scene = obs_sceneitem_get_scene(sceneItem);
		if (!scene) {
			return;
		}
		std::string undo_json = backup_scene(scene);
		obs_sceneitem_set_blending_method(sceneItem, OBS_BLEND_METHOD_SRGB_OFF);
		std::string redo_json = backup_scene(scene);
		auto undoName = QString::fromUtf8(obs_frontend_get_locale_string("Undo.BlendingMethod"))
					.arg(QString::fromUtf8(obs_source_get_name(obs_sceneitem_get_source(sceneItem))));
		obs_frontend_add_undo_redo_action(undoName.toUtf8().constData(), undo_redo_scene, undo_redo_scene,
						  undo_json.c_str(), redo_json.c_str(), false);
	});
	a->setCheckable(true);
	a->setChecked(blendingMethod == OBS_BLEND_METHOD_SRGB_OFF);

	popup->addSeparator();
	popup->addMenu(CreateVisibilityTransitionMenu(true, sceneItem));
	popup->addMenu(CreateVisibilityTransitionMenu(false, sceneItem));

	popup->addSeparator();

	auto projectorMenu = popup->addMenu(QString::fromUtf8(obs_frontend_get_locale_string("Projector.Open.Source")));
	AddProjectorMenuMonitors(projectorMenu, parent, SLOT(OpenSourceProjector()));
	projectorMenu->addSeparator();
	a = projectorMenu->addAction(QString::fromUtf8(obs_frontend_get_locale_string("Projector.Window")));
	connect(a, &QAction::triggered, parent, [parent] { QMetaObject::invokeMethod(parent, "OpenSourceProjector"); });
	a->setProperty("monitor", -1);

	obs_source_t *s = obs_sceneitem_get_source(sceneItem);
	popup->addAction(QString::fromUtf8(obs_frontend_get_locale_string("Screenshot.Source")), parent,
			 [s] { obs_frontend_take_source_screenshot(s); });
	popup->addSeparator();
	popup->addAction(QString::fromUtf8(obs_frontend_get_locale_string("Filters")), parent,
			 [s] { obs_frontend_open_source_filters(s); });
	a = popup->addAction(QString::fromUtf8(obs_frontend_get_locale_string("Properties")), parent,
			     [s] { obs_frontend_open_source_properties(s); });
	a->setEnabled(obs_source_configurable(s));
}

static bool copy_save_functions = false;
static void (*obs_frontend_copy_sceneitem_func)(obs_sceneitem_t *item) = nullptr;
static bool (*obs_frontend_can_paste_sceneitem_func)(bool duplicate) = nullptr;
static void (*obs_frontend_paste_sceneitem_func)(obs_scene_t *scene, bool duplicate) = nullptr;

// Clipboard for the copy / paste actions in the source context menu. It is shared by every
// canvas dock and the Sources dock, so what is copied on one canvas can be pasted on another.
// Plain values rather than OBS references, so nothing here outlives libobs.
static std::string copiedPropertiesId;
static std::string copiedProperties;
static bool hasCopiedTransform = false;
static obs_transform_info copiedTransform;
static obs_sceneitem_crop copiedCrop;
static std::string copiedFiltersUuid;

static std::string source_settings_json(obs_source_t *source, obs_data_t *settings)
{
	OBSDataAutoRelease data = obs_data_create();
	obs_data_set_string(data, "uuid", obs_source_get_uuid(source));
	obs_data_set_obj(data, "settings", settings);
	return obs_data_get_json(data);
}

static void apply_source_settings(const char *json)
{
	OBSDataAutoRelease data = obs_data_create_from_json(json);
	OBSSourceAutoRelease source = obs_get_source_by_uuid(obs_data_get_string(data, "uuid"));
	if (!source) {
		return;
	}
	OBSDataAutoRelease settings = obs_data_get_obj(data, "settings");
	obs_source_reset_settings(source, settings);
	obs_source_update_properties(source);
}

void CanvasDock::AddCopyPasteMenuItems(QMenu *popup, OBSSceneItem sceneItem, OBSScene scene)
{
	if (!copy_save_functions) {
		copy_save_functions = true;
		if (obs_get_version() < MAKE_SEMANTIC_VERSION(32, 2, 0)) {
			return;
		}

#ifdef __APPLE__
		auto handle = os_dlopen("obs-frontend-api.dylib");
#else
		auto handle = os_dlopen("obs-frontend-api");
#endif
		obs_frontend_copy_sceneitem_func = (void (*)(obs_sceneitem_t *))os_dlsym(handle, "obs_frontend_copy_sceneitem");
		obs_frontend_can_paste_sceneitem_func =
			(bool (*)(bool duplicate))os_dlsym(handle, "obs_frontend_can_paste_sceneitem");
		obs_frontend_paste_sceneitem_func =
			(void (*)(obs_scene_t *scene, bool duplicate))os_dlsym(handle, "obs_frontend_paste_sceneitem");
		os_dlclose(handle);
	}
	if (obs_frontend_copy_sceneitem_func) {
		auto copyAction = popup->addAction(QString::fromUtf8(obs_frontend_get_locale_string("Copy")),
						   [sceneItem] { obs_frontend_copy_sceneitem_func(sceneItem); });
		copyAction->setEnabled(sceneItem != nullptr);
	}
	if (obs_frontend_can_paste_sceneitem_func && obs_frontend_paste_sceneitem_func) {
		auto pasteAction = popup->addAction(QString::fromUtf8(obs_frontend_get_locale_string("PasteReference")),
						    [scene] { obs_frontend_paste_sceneitem_func(scene, false); });
		pasteAction->setEnabled(obs_frontend_can_paste_sceneitem_func(false));

		pasteAction = popup->addAction(QString::fromUtf8(obs_frontend_get_locale_string("PasteDuplicate")),
					       [scene] { obs_frontend_paste_sceneitem_func(scene, true); });
		pasteAction->setEnabled(obs_frontend_can_paste_sceneitem_func(true));
	}

	popup->addSeparator();
	obs_source_t *itemSource = sceneItem ? obs_sceneitem_get_source(sceneItem) : nullptr;
	// Scenes and groups keep their items in their settings, so those are never copied over.
	const bool plainSource = itemSource && obs_source_get_type(itemSource) != OBS_SOURCE_TYPE_SCENE;

	auto a = popup->addAction(QString::fromUtf8(obs_module_text("CopyProperties")), [sceneItem] {
		auto source = obs_sceneitem_get_source(sceneItem);
		OBSDataAutoRelease settings = obs_source_get_settings(source);
		copiedPropertiesId = obs_source_get_id(source);
		copiedProperties = obs_data_get_json(settings);
	});
	a->setEnabled(plainSource);
	a = popup->addAction(QString::fromUtf8(obs_module_text("PasteProperties")), [sceneItem] {
		auto source = obs_sceneitem_get_source(sceneItem);
		OBSDataAutoRelease oldSettings = obs_source_get_settings(source);
		OBSDataAutoRelease newSettings = obs_data_create_from_json(copiedProperties.c_str());
		std::string undo = source_settings_json(source, oldSettings);
		std::string redo = source_settings_json(source, newSettings);
		apply_source_settings(redo.c_str());
		auto name = QString::fromUtf8(obs_module_text("PasteProperties")) + " '" +
			    QString::fromUtf8(obs_source_get_name(source)) + "'";
		obs_frontend_add_undo_redo_action(name.toUtf8().constData(), apply_source_settings, apply_source_settings,
						  undo.c_str(), redo.c_str(), false);
	});
	// Settings only make sense on a source of the same type.
	a->setEnabled(plainSource && !copiedProperties.empty() && copiedPropertiesId == obs_source_get_id(itemSource));

	a = popup->addAction(QString::fromUtf8(obs_module_text("CopyTransform")), [sceneItem] {
		obs_sceneitem_get_info2(sceneItem, &copiedTransform);
		obs_sceneitem_get_crop(sceneItem, &copiedCrop);
		hasCopiedTransform = true;
	});
	a->setEnabled(sceneItem != nullptr);
	a = popup->addAction(QString::fromUtf8(obs_module_text("PasteTransform")), [sceneItem] {
		auto itemScene = obs_sceneitem_get_scene(sceneItem);
		std::string undo = backup_scene(itemScene);
		obs_sceneitem_defer_update_begin(sceneItem);
		obs_sceneitem_set_info2(sceneItem, &copiedTransform);
		obs_sceneitem_set_crop(sceneItem, &copiedCrop);
		obs_sceneitem_defer_update_end(sceneItem);
		std::string redo = backup_scene(itemScene);
		auto name = QString::fromUtf8(obs_module_text("PasteTransform")) + " '" +
			    QString::fromUtf8(obs_source_get_name(obs_sceneitem_get_source(sceneItem))) + "'";
		obs_frontend_add_undo_redo_action(name.toUtf8().constData(), undo_redo_scene, undo_redo_scene, undo.c_str(),
						  redo.c_str(), false);
	});
	a->setEnabled(sceneItem != nullptr && hasCopiedTransform);

	a = popup->addAction(QString::fromUtf8(obs_module_text("CopyFilters")),
			     [sceneItem] { copiedFiltersUuid = obs_source_get_uuid(obs_sceneitem_get_source(sceneItem)); });
	a->setEnabled(itemSource && obs_source_filter_count(itemSource) > 0);
	a = popup->addAction(QString::fromUtf8(obs_module_text("PasteFilters")), [sceneItem] {
		auto source = obs_sceneitem_get_source(sceneItem);
		OBSSourceAutoRelease from = obs_get_source_by_uuid(copiedFiltersUuid.c_str());
		if (from && from != source) {
			obs_source_copy_filters(source, from);
		}
	});
	a->setEnabled(itemSource && !copiedFiltersUuid.empty());
}

void CanvasDock::AddGroupMenuItems(SourceTree *sl, QMenu *popup)
{
	if (sl->MultipleBaseSelected()) {
		popup->addAction(QString::fromUtf8(obs_frontend_get_locale_string("Basic.Main.GroupItems")), sl,
				 &SourceTree::GroupSelectedItems);
		popup->addSeparator();
	} else if (sl->GroupsSelected()) {
		popup->addAction(QString::fromUtf8(obs_frontend_get_locale_string("Basic.Main.Ungroup")), sl,
				 &SourceTree::UngroupSelectedGroups);
		popup->addSeparator();
	}
}

QMenu *CanvasDock::CreateVisibilityTransitionMenu(bool visible, obs_sceneitem_t *si)
{
	QMenu *menu = new QMenu(QString::fromUtf8(obs_frontend_get_locale_string(visible ? "ShowTransition" : "HideTransition")));

	obs_source_t *curTransition = obs_sceneitem_get_transition(si, visible);
	const char *curId = curTransition ? obs_source_get_id(curTransition) : nullptr;
	int curDuration = (int)obs_sceneitem_get_transition_duration(si, visible);

	if (curDuration <= 0) {
		curDuration = obs_frontend_get_transition_duration();
	}

	QSpinBox *duration = new FocusScrollSpinBox(menu);
	duration->setMinimum(50);
	duration->setSuffix(" ms");
	duration->setMaximum(20000);
	duration->setSingleStep(50);
	duration->setValue(curDuration);

	auto setTransition = [](QAction *a, bool vis, obs_sceneitem_t *si2) {
		std::string id = a->property("transition_id").toString().toUtf8().constData();
		if (id.empty()) {
			obs_sceneitem_set_transition(si2, vis, nullptr);
		} else {
			obs_source_t *tr = obs_sceneitem_get_transition(si2, vis);

			if (!tr || strcmp(id.c_str(), obs_source_get_id(tr)) != 0) {
				QString name = QString::fromUtf8(obs_source_get_name(obs_sceneitem_get_source(si2)));
				name += " ";
				name += QString::fromUtf8(
					obs_frontend_get_locale_string(vis ? "ShowTransition" : "HideTransition"));
				tr = obs_source_create_private(id.c_str(), name.toUtf8().constData(), nullptr);
				obs_sceneitem_set_transition(si2, vis, tr);
				obs_source_release(tr);

				int dur = (int)obs_sceneitem_get_transition_duration(si2, vis);
				if (dur <= 0) {
					dur = obs_frontend_get_transition_duration();
					obs_sceneitem_set_transition_duration(si2, vis, dur);
				}
			}
			if (obs_source_configurable(tr)) {
				obs_frontend_open_source_properties(tr);
			}
		}
	};
	auto setDuration = [visible, si](int dur) {
		obs_sceneitem_set_transition_duration(si, visible, dur);
	};
	connect(duration, (void (QSpinBox::*)(int))&QSpinBox::valueChanged, setDuration);

	QAction *a = menu->addAction(QString::fromUtf8(obs_frontend_get_locale_string("None")));
	a->setProperty("transition_id", QString::fromUtf8(""));
	a->setCheckable(true);
	a->setChecked(!curId);
	connect(a, &QAction::triggered, std::bind(setTransition, a, visible, si));
	size_t idx = 0;
	const char *id;
	while (obs_enum_transition_types(idx++, &id)) {
		const char *name = obs_source_get_display_name(id);
		const bool match = id && curId && strcmp(id, curId) == 0;
		a = menu->addAction(QString::fromUtf8(name));
		a->setProperty("transition_id", QString::fromUtf8(id));
		a->setCheckable(true);
		a->setChecked(match);
		connect(a, &QAction::triggered, std::bind(setTransition, a, visible, si));
	}

	QWidgetAction *durationAction = new QWidgetAction(menu);
	durationAction->setDefaultWidget(duration);

	menu->addSeparator();
	menu->addAction(durationAction);
	if (curId && obs_is_source_configurable(curId)) {
		menu->addSeparator();
		menu->addAction(QString::fromUtf8(obs_frontend_get_locale_string("Properties")), menu,
				[curTransition] { obs_frontend_open_source_properties(curTransition); });
	}

	return menu;
}

void CanvasDock::AddProjectorMenuMonitors(QMenu *parent, QObject *target, const char *slot)
{

	QList<QScreen *> screens = QGuiApplication::screens();
	for (int i = 0; i < screens.size(); i++) {
		QScreen *screen = screens[i];
		QRect screenGeometry = screen->geometry();
		qreal ratio = screen->devicePixelRatio();
		QString name = "";
#if defined(_WIN32) && QT_VERSION < QT_VERSION_CHECK(6, 4, 0)
		QTextStream fullname(&name);
		fullname << GetMonitorName(screen->name());
		fullname << " (";
		fullname << (i + 1);
		fullname << ")";
#elif defined(__APPLE__) || defined(_WIN32)
		name = screen->name();
#else
		name = screen->model().simplified();

		if (name.length() > 1 && name.endsWith("-")) {
			name.chop(1);
		}
#endif
		name = name.simplified();

		if (name.length() == 0) {
			name = QString("%1 %2")
				       .arg(QString::fromUtf8(obs_frontend_get_locale_string("Display")))
				       .arg(QString::number(i + 1));
		}
		QString str = QString("%1: %2x%3 @ %4,%5")
				      .arg(name, QString::number(screenGeometry.width() * ratio),
					   QString::number(screenGeometry.height() * ratio), QString::number(screenGeometry.x()),
					   QString::number(screenGeometry.y()));

		QAction *a = parent->addAction(str, target, slot);
		a->setProperty("monitor", i);
	}
}

void CanvasDock::LoadScenes()
{
	/* for (uint32_t i = MAX_CHANNELS - 1; i > 0; i--) {
		auto s = obs_get_output_source(i);
		if (s == nullptr) {
			obs_set_output_source(i, transitionAudioWrapper);
			break;
		}
		obs_source_release(s);
	}*/
	if (sceneList) {
		sceneList->clear();
	}
	if (sceneCombo) {
		sceneCombo->clear();
	}

	obs_canvas_enum_scenes(
		canvas,
		[](void *param, obs_source_t *src) {
			auto t = (CanvasDock *)param;

			std::string ssn = obs_canvas_get_name(t->canvas);
			ssn += " ";
			ssn += obs_frontend_get_locale_string("Basic.Hotkeys.SelectScene");
			obs_hotkey_register_source(
				src, "OBSBasic.SelectScene", ssn.c_str(),
				[](void *data, obs_hotkey_id, obs_hotkey_t *key, bool pressed) {
					if (!pressed) {
						return;
					}
					auto p = (CanvasDock *)data;
					auto potential_source = (obs_weak_source_t *)obs_hotkey_get_registerer(key);
					OBSSourceAutoRelease source = obs_weak_source_get_source(potential_source);
					if (source) {
						auto sn = QString::fromUtf8(obs_source_get_name(source));
						QMetaObject::invokeMethod(p, "SwitchScene", Q_ARG(QString, sn), Q_ARG(bool, true));
					}
				},
				t);
			auto sh = obs_source_get_signal_handler(src);
			signal_handler_connect(sh, "rename", source_rename, t);
			signal_handler_connect(sh, "remove", source_remove, t);
			QString name = QString::fromUtf8(obs_source_get_name(src));
			obs_data_t *settings = obs_source_get_settings(src);
			if (t->sceneList) {
				const int order = (int)obs_data_get_int(settings, "order");
				auto sli = new SceneListWidgetItem(name, t->sceneList, order);
				sli->setIcon(QIcon(":/fiji/media/unlinked.svg"));
				t->sceneList->insertItem(order, sli);
				if ((t->currentSceneName.isEmpty() && obs_data_get_bool(settings, "canvas_active")) ||
				    name == t->currentSceneName) {
					for (int j = 0; j < t->sceneList->count(); j++) {
						auto item = t->sceneList->item(j);
						if (item->text() != name) {
							continue;
						}
						t->sceneList->setCurrentItem(item);
					}
				}
			}
			if (t->sceneCombo) {
				t->sceneCombo->addItem(name);
				if ((t->currentSceneName.isEmpty() && obs_data_get_bool(settings, "canvas_active")) ||
				    name == t->currentSceneName) {
					t->sceneCombo->setCurrentText(name);
				}
			}
			obs_data_release(settings);

			return true;
		},
		this);

	if (sceneList) {
		sceneList->sortItems(Qt::AscendingOrder);
		UpdateLinkedScenes();

		if (sceneList->count() == 0) {
			AddScene("", false);
		}

		if (sceneList->currentRow() < 0) {
			sceneList->setCurrentRow(0);
		}
	}
	if (sceneCombo) {
		int selectedIndex = -1;
		for (int idx = 0; idx < sceneCombo->count(); idx++) {
			auto scene = obs_canvas_get_source_by_name(canvas, sceneCombo->itemText(idx).toUtf8().constData());
			auto settings = obs_source_get_settings(scene);
			//const int order = (int)obs_data_get_int(settings, "order");
			//sceneCombo->insertItem(order, sceneCombo->itemText(idx));
			if (obs_data_get_bool(settings, "canvas_active")) {
				selectedIndex = idx;
			}
			obs_data_release(settings);
			obs_source_release(scene);
		}
		if (selectedIndex >= 0) {
			sceneCombo->setCurrentIndex(selectedIndex);
		}

		if (sceneCombo->currentIndex() < 0) {
			sceneCombo->setCurrentIndex(0);
		}
	}
}

void CanvasDock::LoadTransitions()
{
	size_t idx = 0;
	const char *id;
	while (obs_enum_transition_types(idx++, &id)) {
		if (obs_is_source_configurable(id)) {
			continue;
		}
		const char *name = obs_source_get_display_name(id);

		OBSSourceAutoRelease tr = obs_source_create_private(id, name, NULL);
		transitions.emplace_back(tr);

		//signals "transition_stop" and "transition_video_stop"
		//        TransitionFullyStopped TransitionStopped
	}

	obs_data_array_t *transition_array = obs_data_get_array(settings, "transitions");
	if (transition_array) {
		size_t c = obs_data_array_count(transition_array);
		for (size_t i = 0; i < c; i++) {
			obs_data_t *td = obs_data_array_item(transition_array, i);
			if (!td) {
				continue;
			}
			OBSSourceAutoRelease transition = obs_load_private_source(td);
			if (transition) {
				transitions.emplace_back(transition);
			}

			obs_data_release(td);
		}
		obs_data_array_release(transition_array);
	}

	auto current_transition = GetTransition(obs_data_get_string(settings, "transition"));
	if (!current_transition) {
		current_transition = GetTransition(obs_source_get_display_name("fade_transition"));
	}

	SwapTransition(current_transition);

	for (auto t : transitions) {
		auto name = QString::fromUtf8(obs_source_get_name(t));
		transition->addItem(name);
		if (obs_weak_source_references_source(source, t)) {
			transition->setCurrentText(name);
		}
	}
}

void CanvasDock::UpdateLinkedScenes()
{
	struct obs_frontend_source_list scenes = {};
	obs_frontend_get_scenes(&scenes);
	for (size_t i = 0; i < scenes.sources.num; i++) {
		obs_source_t *src = scenes.sources.array[i];
		obs_data_t *settings = obs_source_get_settings(src);
		auto c = obs_data_get_array(settings, "canvas");
		if (c) {
			const auto count = obs_data_array_count(c);
			for (size_t j = 0; j < count; j++) {
				auto item = obs_data_array_item(c, j);
				if (!item) {
					continue;
				}
				if (strcmp(obs_data_get_string(item, "name"), obs_canvas_get_name(canvas)) == 0) {
					auto sn = QString::fromUtf8(obs_data_get_string(item, "scene"));
					auto sil = sceneList->findItems(sn, Qt::MatchExactly);
					for (auto &si : sil) {
						si->setIcon(QIcon(":/fiji/media/linked.svg"));
					}
				} else if (strcmp(obs_data_get_string(item, "name"), "") == 0 &&
					   obs_data_get_int(item, "width") == canvas_width &&
					   obs_data_get_int(item, "height") == canvas_height) {
					obs_data_set_string(item, "name", obs_canvas_get_name(canvas));
					auto sn = QString::fromUtf8(obs_data_get_string(item, "scene"));
					auto sil = sceneList->findItems(sn, Qt::MatchExactly);
					for (auto &si : sil) {
						si->setIcon(QIcon(":/fiji/media/linked.svg"));
					}
				}
				obs_data_release(item);
			}

			obs_data_array_release(c);
		}

		obs_data_release(settings);
	}
	obs_frontend_source_list_free(&scenes);
}

void CanvasDock::source_rename(void *data, calldata_t *calldata)
{
	const auto d = static_cast<CanvasDock *>(data);
	const auto prev_name = QString::fromUtf8(calldata_string(calldata, "prev_name"));
	const auto new_name = QString::fromUtf8(calldata_string(calldata, "new_name"));
	auto source = (obs_source_t *)calldata_ptr(calldata, "source");
	if (!source || !obs_source_is_scene(source)) {
		return;
	}

	struct obs_frontend_source_list scenes = {};
	obs_frontend_get_scenes(&scenes);
	for (size_t i = 0; i < scenes.sources.num; i++) {
		const obs_source_t *src = scenes.sources.array[i];
		auto ss = obs_source_get_settings(src);
		auto c = obs_data_get_array(ss, "canvas");
		obs_data_release(ss);
		if (!c) {
			continue;
		}
		const auto count = obs_data_array_count(c);
		for (size_t j = 0; j < count; j++) {
			auto item = obs_data_array_item(c, j);
			auto n = QString::fromUtf8(obs_data_get_string(item, "scene"));
			if (n == prev_name) {
				obs_data_set_string(item, "scene", calldata_string(calldata, "new_name"));
			}
			obs_data_release(item);
		}
		obs_data_array_release(c);
	}
	obs_frontend_source_list_free(&scenes);

	if (d->sceneList) {
		for (int i = 0; i < d->sceneList->count(); i++) {
			const auto item = d->sceneList->item(i);
			if (item->text() != prev_name) {
				continue;
			}
			item->setText(new_name);
		}
	}
	if (d->sceneCombo) {
		const auto index = d->sceneCombo->findText(prev_name);
		if (index >= 0) {
			d->sceneCombo->setItemText(index, new_name);
		}
	}
}

void CanvasDock::source_add(void *data, calldata_t *calldata)
{
	const auto d = static_cast<CanvasDock *>(data);
	const auto source = (obs_source_t *)calldata_ptr(calldata, "source");
	if (!obs_source_is_scene(source)) {
		return;
	}
	const auto canvas = obs_source_get_canvas(source);
	obs_canvas_release(canvas);
	if (!canvas || canvas != d->canvas) {
		return;
	}
	const auto name = QString::fromUtf8(obs_source_get_name(source));
	if (name.isEmpty()) {
		return;
	}
	QMetaObject::invokeMethod(d, "SceneAdded", Q_ARG(QString, name));
}

void CanvasDock::SceneAdded(const QString sn)
{
	auto scene = obs_canvas_get_source_by_name(canvas, sn.toUtf8().constData());
	if (!scene) {
		return;
	}
	std::string ssn = obs_canvas_get_name(canvas);
	ssn += " ";
	ssn += obs_frontend_get_locale_string("Basic.Hotkeys.SelectScene");
	obs_hotkey_register_source(
		scene, "OBSBasic.SelectScene", ssn.c_str(),
		[](void *data, obs_hotkey_id, obs_hotkey_t *key, bool pressed) {
			if (!pressed) {
				return;
			}
			auto p = (CanvasDock *)data;
			auto potential_source = (obs_weak_source_t *)obs_hotkey_get_registerer(key);
			OBSSourceAutoRelease source = obs_weak_source_get_source(potential_source);
			if (source) {
				auto sn = QString::fromUtf8(obs_source_get_name(source));
				QMetaObject::invokeMethod(p, "SwitchScene", Q_ARG(QString, sn), Q_ARG(bool, true));
			}
		},
		this);
	auto sh = obs_source_get_signal_handler(scene);
	signal_handler_connect(sh, "rename", source_rename, this);
	signal_handler_connect(sh, "remove", source_remove, this);

	if (sceneList) {
		auto sli = new QListWidgetItem(sn, sceneList);
		sli->setIcon(QIcon(":/fiji/media/unlinked.svg"));
		sceneList->addItem(sli);
	}
	if (sceneCombo) {
		sceneCombo->addItem(sn);
	}
}

void CanvasDock::source_remove(void *data, calldata_t *calldata)
{
	const auto d = static_cast<CanvasDock *>(data);
	const auto source = (obs_source_t *)calldata_ptr(calldata, "source");
	if (!obs_source_is_scene(source)) {
		return;
	}
	const auto canvas = obs_source_get_canvas(source);
	obs_canvas_release(canvas);
	if (!canvas || canvas != d->canvas) {
		return;
	}
	if (obs_weak_source_references_source(d->source, source) || source == obs_scene_get_source(d->scene) ||
	    source == obs_scene_get_source(d->programScene)) {
		QMetaObject::invokeMethod(d, "SwitchScene", Q_ARG(QString, ""), Q_ARG(bool, false));
	}
	const auto name = QString::fromUtf8(obs_source_get_name(source));
	if (name.isEmpty()) {
		return;
	}
	QMetaObject::invokeMethod(d, "SceneRemoved", Q_ARG(QString, name));
}

void CanvasDock::SceneRemoved(const QString name)
{
	if (sceneList) {
		for (int i = 0; i < sceneList->count(); i++) {
			auto item = sceneList->item(i);
			if (item->text() != name) {
				continue;
			}
			sceneList->takeItem(i);
		}
		auto r = sceneList->currentRow();
		auto c = sceneList->count();
		if ((r < 0 && c > 0) || r >= c) {
			sceneList->setCurrentRow(0);
		}
	}
	if (sceneCombo) {
		auto index = sceneCombo->findText(name);
		if (index >= 0) {
			sceneCombo->removeItem(index);
		}
		if (sceneCombo->currentIndex() < 0 && sceneCombo->count() > 0) {
			sceneCombo->setCurrentIndex(0);
		}
	}
}

void CanvasDock::AddSceneItem(OBSSceneItem item, bool no_select)
{
	obs_scene_t *add_scene = obs_sceneitem_get_scene(item);

	if (scene == add_scene) {
		sourceList->Add(item);
	}

	if (no_select) {
		return;
	}

	obs_scene_enum_items(add_scene, select_one, (obs_sceneitem_t *)item);
}

bool CanvasDock::select_one(obs_scene_t *scene, obs_sceneitem_t *item, void *param)
{
	obs_sceneitem_t *selectedItem = reinterpret_cast<obs_sceneitem_t *>(param);
	if (obs_sceneitem_is_group(item)) {
		obs_sceneitem_group_enum_items(item, select_one, param);
	}

	obs_sceneitem_select(item, (selectedItem == item));

	UNUSED_PARAMETER(scene);
	return true;
}

void CanvasDock::RefreshSources(OBSScene refresh_scene)
{
	if (refresh_scene != scene || sourceList->IgnoreReorder()) {
		return;
	}

	sourceList->RefreshItems();
}

void CanvasDock::ReorderSources(OBSScene order_scene)
{
	if (order_scene != scene || sourceList->IgnoreReorder()) {
		return;
	}

	sourceList->ReorderItems();
}

void CanvasDock::SwitchBackToSelectedTransition()
{
	auto tn = transition->currentText().toUtf8();
	auto transition = GetTransition(tn.constData());
	SwapTransition(transition);
}

void CanvasDock::ShowPreviewMenu()
{
	QMenu popup(this);
	QAction *a =
		popup.addAction(QString::fromUtf8(obs_frontend_get_locale_string("Basic.Main.Preview.Disable")), [this] {
			preview_disabled = !preview_disabled;
			obs_display_set_enabled(preview->GetDisplay(), !preview_disabled);
			preview->setVisible(!preview_disabled);
			previewDisabledWidget->setVisible(preview_disabled);
		});
	auto projectorMenu = popup.addMenu(QString::fromUtf8(obs_frontend_get_locale_string("Projector.Open.Preview")));
	AddProjectorMenuMonitors(projectorMenu, this, SLOT(OpenPreviewProjector()));
	projectorMenu->addSeparator();
	a = projectorMenu->addAction(QString::fromUtf8(obs_frontend_get_locale_string("Projector.Window")),
				     [this] { OpenProjector(-1); });

	a = popup.addAction(QString::fromUtf8(obs_frontend_get_locale_string("Basic.MainMenu.Edit.LockPreview")), this,
			    [this] { locked = !locked; });
	a->setCheckable(true);
	a->setChecked(locked);

	if (settings) {
		a = popup.addAction(QString::fromUtf8(obs_module_text("StudioMode")), this,
				    [this] { SetStudioMode(!studioMode); });
		a->setCheckable(true);
		a->setChecked(studioMode);
		a = popup.addAction(QString::fromUtf8(obs_module_text("StudioModeSwap")), this, [this] {
			studioSwap = !studioSwap;
			obs_data_set_bool(settings, "studio_swap", studioSwap);
		});
		a->setCheckable(true);
		a->setChecked(studioSwap);
	}

	popup.addAction(fiji::view::imageIcon(),
			QString::fromUtf8(obs_frontend_get_locale_string("Screenshot")), this, [this] {
				auto s = obs_weak_source_get_source(source);
				obs_frontend_take_source_screenshot(s);
				obs_source_release(s);
			});

	popup.addMenu(CreateAddSourcePopupMenu(this));

	popup.addSeparator();

	OBSSceneItem sceneItem = fiji::obs::CanvasEditor::selectedItem(scene);
	AddGroupMenuItems(sourceList, &popup);
	AddCopyPasteMenuItems(&popup, sceneItem, scene);
	if (sceneItem) {
		AddSceneItemMenuItems(&popup, sceneItem);
	}
	popup.exec(QCursor::pos());
}

OBSEventFilter *CanvasDock::BuildEventFilter()
{
	return new OBSEventFilter([this](QObject *obj, QEvent *event) {
		UNUSED_PARAMETER(obj);

		if (!scene) {
			return false;
		}
		switch (event->type()) {
		case QEvent::MouseButtonPress:
			return editor_->mousePress(static_cast<QMouseEvent *>(event));
		case QEvent::MouseButtonRelease:
			{
			auto mouse = static_cast<QMouseEvent *>(event);
			if (!editor_->isMouseDown() && mouse->button() == Qt::RightButton) {
				if (scrollMode) {
					setCursor(Qt::OpenHandCursor);
				}
				ShowPreviewMenu();
				return true;
			}
			return editor_->mouseRelease(mouse);
		}
		//case QEvent::MouseButtonDblClick:			return this->HandleMouseClickEvent(				static_cast<QMouseEvent *>(event));
		case QEvent::MouseMove:
			return editor_->mouseMove(static_cast<QMouseEvent *>(event));
		//case QEvent::Enter:
		case QEvent::Leave:
			return editor_->mouseLeave();
		case QEvent::Wheel:
			return editor_->wheel(static_cast<QWheelEvent *>(event));
		//case QEvent::FocusIn:
		//case QEvent::FocusOut:
		case QEvent::KeyPress:
			return editor_->keyPress(static_cast<QKeyEvent *>(event));
		case QEvent::KeyRelease:
			return editor_->keyRelease(static_cast<QKeyEvent *>(event));
		default:
			return false;
		}
	});
}

void CanvasDock::AddSourceFromAction()
{
	QAction *a = qobject_cast<QAction *>(sender());
	if (!a) {
		return;
	}

	auto t = a->data().toString();
	auto idUtf8 = t.toUtf8();
	const char *id = idUtf8.constData();
	if (id && *id && strlen(id)) {
		const char *v_id = obs_get_latest_input_type_id(id);
		QString placeHolderText = QString::fromUtf8(obs_source_get_display_name(v_id));
		QString text = placeHolderText;
		int i = 2;
		OBSSourceAutoRelease s = nullptr;
		obs_source_t *created_source = nullptr;
		if (obs_get_source_output_flags(id) & OBS_SOURCE_REQUIRES_CANVAS) {
			while ((s = obs_canvas_get_source_by_name(canvas, text.toUtf8().constData()))) {
				text = QString("%1 %2").arg(placeHolderText).arg(i++);
			}
			created_source = obs_scene_get_source(obs_canvas_scene_create(canvas, text.toUtf8().constData()));
		} else {
			while ((s = obs_get_source_by_name(text.toUtf8().constData()))) {
				text = QString("%1 %2").arg(placeHolderText).arg(i++);
			}
			created_source = obs_source_create(v_id, text.toUtf8().constData(), nullptr, nullptr);
		}
		obs_scene_add(scene, created_source);
		if (obs_source_configurable(created_source)) {
			obs_frontend_open_source_properties(created_source);
		}
		obs_source_release(created_source);
	}
}

void CanvasDock::MainSceneChanged()
{
	auto current_scene = obs_frontend_get_current_scene();
	if (!current_scene) {
		//if (linkedButton)
		//	linkedButton->setChecked(false);
		return;
	}

	auto ss = obs_source_get_settings(current_scene);
	obs_source_release(current_scene);
	auto c = obs_data_get_array(ss, "canvas");
	obs_data_release(ss);
	if (!c) {
		//if (linkedButton)
		//	linkedButton->setChecked(false);
		return;
	}
	const auto count = obs_data_array_count(c);
	obs_data_t *found = nullptr;
	for (size_t i = 0; i < count; i++) {
		auto item = obs_data_array_item(c, i);
		if (!item) {
			continue;
		}
		if (strcmp(obs_data_get_string(item, "name"), obs_canvas_get_name(canvas)) == 0) {
			found = item;
			break;
		} else if (strcmp(obs_data_get_string(item, "name"), "") == 0 && obs_data_get_int(item, "width") == canvas_width &&
			   obs_data_get_int(item, "height") == canvas_height) {
			obs_data_set_string(item, "name", obs_canvas_get_name(canvas));
			found = item;
			break;
		}
		obs_data_release(item);
	}
	if (found) {
		auto sn = QString::fromUtf8(obs_data_get_string(found, "scene"));
		SwitchScene(sn);
		//if (linkedButton)
		//	linkedButton->setChecked(true);
	} // else if (linkedButton) {
	//	linkedButton->setChecked(false);
	//}
	obs_data_release(found);
	obs_data_array_release(c);
}

void CanvasDock::save_load(obs_data_t *save_data, bool saving, void *param)
{
	UNUSED_PARAMETER(save_data);
	CanvasDock *window = static_cast<CanvasDock *>(param);
	if (saving) {
		if (window->sceneList) {
			auto c = window->sceneList->count();
			for (int row = 0; row < c; row++) {
				auto scene_name = window->sceneList->item(row)->text();
				auto scene = obs_canvas_get_source_by_name(window->canvas, scene_name.toUtf8().constData());
				if (scene) {
					auto settings = obs_source_get_settings(scene);
					obs_data_set_int(settings, "order", row);
					obs_data_set_bool(settings, "canvas_active", scene_name == window->currentSceneName);
					obs_data_release(settings);
					obs_source_release(scene);
				}
			}
		}
		if (window->sceneCombo) {
			auto c = window->sceneCombo->count();
			for (int row = 0; row < c; row++) {
				auto scene_name = window->sceneCombo->itemText(row);
				auto scene = obs_canvas_get_source_by_name(window->canvas, scene_name.toUtf8().constData());
				if (scene) {
					auto settings = obs_source_get_settings(scene);
					obs_data_set_int(settings, "order", row);
					obs_data_set_bool(settings, "canvas_active", scene_name == window->currentSceneName);
					obs_data_release(settings);
					obs_source_release(scene);
				}
			}
		}
	} else {
		if (window->canvas && obs_canvas_removed(window->canvas)) {
			obs_canvas_release(window->canvas);
			window->canvas = nullptr;
		}
		if (!window->canvas) {
			window->canvas = obs_get_canvas_by_name(window->canvas_name.c_str());
			if (window->canvas) {
				if (window->canvas && obs_canvas_removed(window->canvas)) {
					obs_canvas_release(window->canvas);
					window->canvas = nullptr;
				} else if (!window->settings && window->canvas &&
					   obs_canvas_get_flags(window->canvas) != SCENE_REF) {
					obs_frontend_remove_canvas(window->canvas);
					obs_canvas_remove(window->canvas);
					obs_canvas_release(window->canvas);
					window->canvas = nullptr;
				}
			}
		}
		if (!window->settings) {
			obs_video_info ovi;
			obs_get_video_info(&ovi);
			if (!window->canvas) {
				window->canvas = obs_frontend_add_canvas(window->canvas_name.c_str(), &ovi, SCENE_REF);
				blog(LOG_INFO, "[Fiji Suite] Add frontend canvas '%s'", window->canvas_name.c_str());
			} else if (obs_canvas_reset_video(window->canvas, &ovi)) {
				blog(LOG_INFO, "[Fiji Suite] Reset video on canvas '%s' to %ux%u",
				     obs_canvas_get_name(window->canvas), ovi.base_width, ovi.base_height);
			} else {
				blog(LOG_ERROR, "[Fiji Suite] Failed to reset video on canvas '%s'",
				     obs_canvas_get_name(window->canvas));
			}
			if (window->canvas) {
				auto sh = obs_canvas_get_signal_handler(window->canvas);
				if (sh) {
					signal_handler_disconnect(sh, "source_add", source_add, window);
					signal_handler_connect(sh, "source_add", source_add, window);
				}
			}
			if (modesTabBar) {
				auto index = modesTabBar->currentIndex();
				if (index >= 0) {
					auto d = modesTabBar->tabData(modesTabBar->currentIndex());
					if (!d.isNull() && d.isValid() && !d.toString().isEmpty()) {
						window->LoadMode(d.toString());
					} else {
						window->LoadMode(modesTabBar->tabText(index));
					}
				}
			}
			window->LoadScenes();
			window->LogScenes();
		}
	}
}

void CanvasDock::LoadMode(QString mode)
{
	if (panel_split && settings) {
		panel_split->blockSignals(true);
		std::string setting_name = "panel_split_" + mode.toStdString();
		auto state = obs_data_get_string(settings, setting_name.c_str());
		if (state[0] == '\0') {
			std::transform(setting_name.begin(), setting_name.end(), setting_name.begin(),
				       [](unsigned char c) { return std::tolower(c); });
			state = obs_data_get_string(settings, setting_name.c_str());
		}
		setting_name = "panel_split_automatic_" + mode.toStdString();
		obs_data_set_default_bool(settings, setting_name.c_str(), true);
		panel_split->automaticSwitching = obs_data_get_bool(settings, setting_name.c_str());
		setting_name = "panel_split_horizontal_" + mode.toStdString();
		panel_split->setOrientation(obs_data_get_bool(settings, setting_name.c_str()) ? Qt::Horizontal : Qt::Vertical);
		setting_name = "panel_split_order_" + mode.toStdString();
		auto order = obs_data_get_string(settings, setting_name.c_str());
		if (order[0] != '\0') {
			panel_split->restorePanelOrder(QString::fromUtf8(order));
		}
		if (state[0] != '\0') {
			panel_split->restoreState(QByteArray::fromBase64(state));
		}
		panel_split->blockSignals(false);
	}
	if (canvas_split) {
		canvas_split->blockSignals(true);
		auto state = "";
		if (settings) {
			std::string setting_name = "canvas_split_" + mode.toStdString();
			state = obs_data_get_string(settings, setting_name.c_str());
			if (state[0] == '\0') {
				setting_name = "canvas_split_" + mode.toLower().toStdString();
				state = obs_data_get_string(settings, setting_name.c_str());
			}
			setting_name = "canvas_split_automatic_" + mode.toStdString();
			obs_data_set_default_bool(settings, setting_name.c_str(), true);
			canvas_split->automaticSwitching = obs_data_get_bool(settings, setting_name.c_str());
			setting_name = "canvas_split_horizontal_" + mode.toStdString();
			canvas_split->setOrientation(obs_data_get_bool(settings, setting_name.c_str()) ? Qt::Horizontal
												       : Qt::Vertical);
			setting_name = "canvas_split_order_" + mode.toStdString();
			auto order = obs_data_get_string(settings, setting_name.c_str());
			if (order[0] != '\0') {
				canvas_split->restorePanelOrder(QString::fromUtf8(order));
			}
		} else if (current_profile_config) {
			std::string setting_name = canvas_name + "_canvas_split_" + mode.toStdString();
			state = obs_data_get_string(current_profile_config, setting_name.c_str());
			if (state[0] == '\0') {
				setting_name = canvas_name + "_canvas_split_" + mode.toLower().toStdString();
				state = obs_data_get_string(current_profile_config, setting_name.c_str());
			}
			setting_name = canvas_name + "_canvas_split_automatic_" + mode.toStdString();
			obs_data_set_default_bool(current_profile_config, setting_name.c_str(), true);
			canvas_split->automaticSwitching = obs_data_get_bool(current_profile_config, setting_name.c_str());
			setting_name = canvas_name + "_canvas_split_horizontal_" + mode.toStdString();
			canvas_split->setOrientation(
				obs_data_get_bool(current_profile_config, setting_name.c_str()) ? Qt::Horizontal : Qt::Vertical);
			setting_name = canvas_name + "_canvas_split_order_" + mode.toStdString();
			auto order = obs_data_get_string(current_profile_config, setting_name.c_str());
			if (order[0] != '\0') {
				canvas_split->restorePanelOrder(QString::fromUtf8(order));
			}
		}
		if (state[0] != '\0') {
			canvas_split->restoreState(QByteArray::fromBase64(state));
		}
		canvas_split->blockSignals(false);
	}
}

void CanvasDock::UpdateSettings(obs_data_t *s)
{
	if (s) {
		obs_data_release(settings);
		settings = s;
	}

	auto c = color_from_int(obs_data_get_int(settings, "color"));
	setStyleSheet(QString::fromUtf8("#contextContainer { border: 2px solid %1}").arg(c.name(QColor::HexRgb)));

	canvas_width = (uint32_t)obs_data_get_int(settings, "width");
	if (canvas_width < 1) {
		canvas_width = 1080;
	}
	canvas_height = (uint32_t)obs_data_get_int(settings, "height");
	if (canvas_height < 1) {
		canvas_height = 1920;
	}

	obs_video_info ovi;
	if (obs_canvas_get_video_info(canvas, &ovi) && (ovi.base_width != canvas_width || ovi.base_height != canvas_height ||
							ovi.output_width != canvas_width || ovi.output_height != canvas_height)) {
		obs_get_video_info(&ovi);
		ovi.base_height = canvas_height;
		ovi.base_width = canvas_width;
		ovi.output_height = canvas_height;
		ovi.output_width = canvas_width;
		if (obs_canvas_reset_video(canvas, &ovi)) {
			blog(LOG_INFO, "[Fiji Suite] Canvas '%s' reset video %ux%u", obs_canvas_get_name(canvas),
			     canvas_width, canvas_height);
		} else {
			blog(LOG_ERROR, "[Fiji Suite] Failed to reset video on canvas '%s'", obs_canvas_get_name(canvas));
		}
	}
}

void CanvasDock::reset_live_state()
{
	if (panel_split) {
		panel_split->restorePanelOrder("scenesGroup,sourcesGroup,transitionsGroup");
		panel_split->setSizes({1, 0, 0});
	}
	canvas_split->restorePanelOrder(panel_split ? "canvasPreview,panelSplit" : "canvasPreview,sourcesGroup");
	canvas_split->setSizes({1, 0});
}

void CanvasDock::reset_build_state()
{
	canvas_split->restorePanelOrder(panel_split ? "panelSplit,canvasPreview" : "sourcesGroup,canvasPreview");
	if (panel_split) {
		panel_split->restorePanelOrder("scenesGroup,sourcesGroup,transitionsGroup");
	}
	canvas_split->setSizes({0, 1});
	if (panel_split) {
		panel_split->setSizes({1, 1, 1});
	}
}

void CanvasDock::LogScenes()
{
	blog(LOG_INFO, "------------------------------------------------");
	blog(LOG_INFO, "[Fiji Suite] Canvas '%s' scenes:", obs_canvas_get_name(canvas));
	if (sceneList) {
		for (int j = 0; j < sceneList->count(); j++) {
			auto item = sceneList->item(j);
			blog(LOG_INFO, "- scene '%s':", item->text().toUtf8().constData());
			auto scene = obs_canvas_get_scene_by_name(canvas, item->text().toUtf8().constData());
			obs_scene_enum_items(scene, LogSceneItem, (void *)(intptr_t)1);
			obs_source_enum_filters(obs_scene_get_source(scene), LogFilter, (void *)(intptr_t)1);

			obs_scene_release(scene);
		}
	} else if (sceneCombo) {
		for (int j = 0; j < sceneCombo->count(); j++) {
			auto scene_name = sceneCombo->itemText(j);
			blog(LOG_INFO, "- scene '%s':", scene_name.toUtf8().constData());
			auto scene = obs_canvas_get_scene_by_name(canvas, scene_name.toUtf8().constData());
			obs_scene_enum_items(scene, LogSceneItem, (void *)(intptr_t)1);
			obs_source_enum_filters(obs_scene_get_source(scene), LogFilter, (void *)(intptr_t)1);
			obs_scene_release(scene);
		}
	}
	blog(LOG_INFO, "------------------------------------------------");
}

bool CanvasDock::LogSceneItem(obs_scene_t *, obs_sceneitem_t *item, void *v_val)
{
	obs_source_t *source = obs_sceneitem_get_source(item);
	const char *name = obs_source_get_name(source);
	const char *id = obs_source_get_id(source);
	int indent_count = (int)(intptr_t)v_val;
	std::string indent;

	for (int i = 0; i < indent_count; i++) {
		indent += "    ";
	}

	blog(LOG_INFO, "%s- source: '%s' (%s)", indent.c_str(), name, id);

	if (obs_source_get_output_flags(source) & OBS_SOURCE_AUDIO) {
		const uint32_t all_mixers = (1 << MAX_AUDIO_MIXES) - 1;
		uint32_t mixers = obs_source_get_audio_mixers(source);
		if (mixers == 0) {
			blog(LOG_INFO, "    %s- audio tracks: none", indent.c_str());
		} else if ((mixers & all_mixers) != all_mixers) {
			std::string tracks;
			for (uint32_t i = 0; i < MAX_AUDIO_MIXES; i++) {
				if (mixers & (1 << i)) {
					tracks += " ";
					tracks += std::to_string(i + 1);
				}
			}
			blog(LOG_INFO, "    %s- audio tracks:%s", indent.c_str(), tracks.c_str());
		}

#if LIBOBS_API_VER >= MAKE_SEMANTIC_VERSION(33, 0, 0)
		bool monitoring = obs_source_get_monitoring_enabled(source);
		if (monitoring) {
			blog(LOG_INFO, "    %s- monitoring: enabled", indent.c_str());
		}
#else
		obs_monitoring_type monitoring_type = obs_source_get_monitoring_type(source);
		if (monitoring_type != OBS_MONITORING_TYPE_NONE) {
			const char *type = (monitoring_type == OBS_MONITORING_TYPE_MONITOR_ONLY) ? "monitor only"
												 : "monitor and output";
			blog(LOG_INFO, "    %s- monitoring: %s", indent.c_str(), type);
		}
#endif
	}
	int child_indent = 1 + indent_count;
	obs_source_enum_filters(source, LogFilter, (void *)(intptr_t)child_indent);

	obs_source_t *show_tn = obs_sceneitem_get_transition(item, true);
	obs_source_t *hide_tn = obs_sceneitem_get_transition(item, false);
	if (show_tn) {
		blog(LOG_INFO, "    %s- show: '%s' (%s)", indent.c_str(), obs_source_get_name(show_tn), obs_source_get_id(show_tn));
	}
	if (hide_tn) {
		blog(LOG_INFO, "    %s- hide: '%s' (%s)", indent.c_str(), obs_source_get_name(hide_tn), obs_source_get_id(hide_tn));
	}

	if (obs_sceneitem_is_group(item)) {
		obs_sceneitem_group_enum_items(item, LogSceneItem, (void *)(intptr_t)child_indent);
	}
	return true;
}

void CanvasDock::LogFilter(obs_source_t *, obs_source_t *filter, void *v_val)
{
	const char *name = obs_source_get_name(filter);
	const char *id = obs_source_get_id(filter);
	int val = (int)(intptr_t)v_val;
	std::string indent;

	for (int i = 0; i < val; i++) {
		indent += "    ";
	}

	blog(LOG_INFO, "%s- filter: '%s' (%s)", indent.c_str(), name, id);
}

void CanvasDock::OpenPreviewProjector()
{
	int monitor = sender()->property("monitor").toInt();
	OpenProjector(monitor);
}

void CanvasDock::OpenSourceProjector()
{
	int monitor = sender()->property("monitor").toInt();
	if (monitor > 9 || monitor > QGuiApplication::screens().size() - 1) {
		return;
	}
	OBSSceneItem item = fiji::obs::CanvasEditor::selectedItem(scene);
	if (!item) {
		return;
	}

	obs_source_t *open_source = obs_sceneitem_get_source(item);
	if (!open_source) {
		return;
	}
	if (obs_source_get_output_flags(open_source) & OBS_SOURCE_REQUIRES_CANVAS) {
		auto config = obs_frontend_get_user_config();
		if (config) {
			bool closeProjectors = config_get_bool(config, "BasicWindow", "CloseExistingProjectors");

			if (closeProjectors && monitor > -1) {
				for (size_t i = projectors.size(); i > 0; i--) {
					size_t idx = i - 1;
					if (projectors[idx]->GetMonitor() == monitor) {
						DeleteProjector(projectors[idx]);
					}
				}
			}
		}

		OBSProjector *projector =
			new OBSProjector(nullptr, open_source, monitor, [this](OBSProjector *p) { DeleteProjector(p); });

		projectors.emplace_back(projector);
	} else {
		obs_frontend_open_projector("Source", monitor, nullptr, obs_source_get_name(open_source));
	}
}

void CanvasDock::DeleteProjector(OBSProjector *projector)
{
	for (size_t i = 0; i < projectors.size(); i++) {
		if (projectors[i] == projector) {
			projectors[i]->deleteLater();
			projectors.erase(projectors.begin() + i);
			break;
		}
	}
}

OBSProjector *CanvasDock::OpenProjector(int monitor)
{
	/* seriously?  10 monitors? */
	if (monitor > 9 || monitor > QGuiApplication::screens().size() - 1) {
		return nullptr;
	}
	auto config = obs_frontend_get_user_config();
	if (!config) {
		return nullptr;
	}

	bool closeProjectors = config_get_bool(config, "BasicWindow", "CloseExistingProjectors");

	if (closeProjectors && monitor > -1) {
		for (size_t i = projectors.size(); i > 0; i--) {
			size_t idx = i - 1;
			if (projectors[idx]->GetMonitor() == monitor) {
				DeleteProjector(projectors[idx]);
			}
		}
	}

	OBSProjector *projector = new OBSProjector(canvas, nullptr, monitor, [this](OBSProjector *p) { DeleteProjector(p); });

	projectors.emplace_back(projector);

	return projector;
}

void CanvasDock::SetPanelVisible(const QString &panel_name, bool visible)
{
	if (panel_name == "canvas") {
		auto canvas_sizes = canvas_split->sizes();
		if (canvas_sizes[0] == 0 && visible) {
			canvas_split->setSizes({1, canvas_sizes[1] > 0 ? 1 : 0});
		} else if (canvas_sizes[0] > 0 && !visible) {
			canvas_split->setSizes({0, 1});
		}
	} else if (panel_name == "scenes") {
		auto canvas_sizes = canvas_split->sizes();
		auto panel_sizes = panel_split->sizes();
		if (canvas_sizes[1] == 0 && visible) {
			canvas_split->setSizes({canvas_sizes[0] > 0 ? 1 : 0, 1});
		} else if (canvas_sizes[1] > 0 && !visible && panel_sizes[1] == 0 && panel_sizes[2] == 0) {
			canvas_split->setSizes({1, 0});
		}

		if (panel_sizes[0] == 0 && visible) {
			panel_split->setSizes({1, panel_sizes[1] > 0 ? 1 : 0, panel_sizes[2] > 0 ? 1 : 0});
		} else if (panel_sizes[0] > 0 && !visible) {
			panel_split->setSizes({0, panel_sizes[1] > 0 ? 1 : 0, panel_sizes[2] > 0 ? 1 : 0});
		}
	} else if (panel_name == "sources") {
		auto canvas_sizes = canvas_split->sizes();
		auto panel_sizes = panel_split->sizes();
		if (canvas_sizes[1] == 0 && visible) {
			canvas_split->setSizes({canvas_sizes[0] > 0 ? 1 : 0, 1});
		} else if (canvas_sizes[1] > 0 && !visible && panel_sizes[0] == 0 && panel_sizes[2] == 0) {
			canvas_split->setSizes({1, 0});
		}

		if (panel_sizes[1] == 0 && visible) {
			panel_split->setSizes({panel_sizes[0] > 0 ? 1 : 0, 1, panel_sizes[2] > 0 ? 1 : 0});
		} else if (panel_sizes[1] > 0 && !visible) {
			panel_split->setSizes({panel_sizes[0] > 0 ? 1 : 0, 0, panel_sizes[2] > 0 ? 1 : 0});
		}
	} else if (panel_name == "transitions") {
		auto canvas_sizes = canvas_split->sizes();
		auto panel_sizes = panel_split->sizes();
		if (canvas_sizes[1] == 0 && visible) {
			canvas_split->setSizes({canvas_sizes[0] > 0 ? 1 : 0, 1});
		} else if (canvas_sizes[1] > 0 && !visible && panel_sizes[0] == 0 && panel_sizes[1] == 0) {
			canvas_split->setSizes({1, 0});
		}

		if (panel_sizes[2] == 0 && visible) {
			panel_split->setSizes({panel_sizes[0] > 0 ? 1 : 0, panel_sizes[1] > 0 ? 1 : 0, 1});
		} else if (panel_sizes[2] > 0 && !visible) {
			panel_split->setSizes({panel_sizes[0] > 0 ? 1 : 0, panel_sizes[1] > 0 ? 1 : 0, 0});
		}
	}
}

// The canvas's private transitions behind the Transitions dock's port (fiji::obs::TransitionSet).
class CanvasDockTransitions final : public fiji::obs::TransitionSet {
public:
	explicit CanvasDockTransitions(CanvasDock &dock) : dock(dock) {}

	bool ownList() const override { return true; }

	QList<fiji::model::TransitionInfo> transitions() override
	{
		QList<fiji::model::TransitionInfo> out;
		for (const auto &t : dock.transitions) {
			out.append({QString::fromUtf8(obs_source_get_name(t)), obs_is_source_configurable(obs_source_get_id(t))});
		}
		return out;
	}

	QString current() override { return dock.transition->currentText(); }

	void select(const QString &name) override { dock.SetSelectedTransition(name); }

	bool copyFromMain(const QString &mainName) override
	{
		const QByteArray wanted = mainName.toUtf8();
		obs_frontend_source_list list = {};
		obs_frontend_get_transitions(&list);
		OBSSourceAutoRelease copy;
		for (size_t i = 0; i < list.sources.num; i++) {
			obs_source_t *tr = list.sources.array[i];
			if (wanted == obs_source_get_name(tr)) {
				OBSDataAutoRelease d = obs_save_source(tr);
				copy = obs_load_private_source(d);
				break;
			}
		}
		obs_frontend_source_list_free(&list);
		if (!copy) {
			return false;
		}
		append(copy);
		return true;
	}

	bool addNew(const QString &typeId, const QString &name) override
	{
		OBSSourceAutoRelease t =
			obs_source_create_private(typeId.toUtf8().constData(), name.toUtf8().constData(), nullptr);
		if (!t) {
			return false;
		}
		append(t);
		obs_frontend_open_source_properties(t);
		return true;
	}

	bool remove(const QString &name) override
	{
		const QByteArray n = name.toUtf8();
		for (auto it = dock.transitions.begin(); it != dock.transitions.end(); ++it) {
			if (n == obs_source_get_name(it->Get())) {
				if (!obs_is_source_configurable(obs_source_get_id(it->Get()))) {
					return false;
				}
				dock.transitions.erase(it);
				break;
			}
		}
		for (int idx = dock.transition->count() - 1; idx >= 0; --idx) {
			if (dock.transition->itemText(idx) == name) {
				dock.transition->removeItem(idx);
			}
		}
		if (dock.transition->currentIndex() < 0) {
			dock.transition->setCurrentIndex(0);
		}
		return true;
	}

	bool rename(const QString &name, const QString &newName) override
	{
		obs_source_t *t = dock.GetTransition(name.toUtf8().constData());
		if (!t) {
			return false;
		}
		obs_source_set_name(t, newName.toUtf8().constData());
		for (int idx = 0; idx < dock.transition->count(); ++idx) {
			if (dock.transition->itemText(idx) == name) {
				dock.transition->setItemText(idx, newName);
			}
		}
		return true;
	}

	void openProperties(const QString &name) override
	{
		if (obs_source_t *t = dock.GetTransition(name.toUtf8().constData())) {
			obs_frontend_open_source_properties(t);
		}
	}

private:
	// Adds a transition to the canvas and selects it.
	void append(obs_source_t *t)
	{
		const auto n = QString::fromUtf8(obs_source_get_name(t));
		dock.transitions.emplace_back(t);
		dock.transition->addItem(n);
		dock.transition->setCurrentText(n);
	}

	CanvasDock &dock;
};

fiji::obs::TransitionSet *CanvasDock::GetTransitionSet()
{
	if (!transitionSet) {
		transitionSet = std::make_unique<CanvasDockTransitions>(*this);
	}
	return transitionSet.get();
}

void CanvasDock::SetSelectedTransition(const QString &transition_name)
{
	auto pos = transition->findText(transition_name);
	if (pos >= 0) {
		transition->setCurrentIndex(pos);
	}
}

void CanvasDock::AddTransition(const char *source_type, const char *name, obs_data_t *settings)
{
	if (!source_type || source_type[0] == '\0') {
		return;
	}
	if (!name || name[0] == '\0') {
		return;
	}
	for (auto tr : transitions) {
		if (strcmp(obs_source_get_name(tr), name) == 0) {
			return;
		}
	}

	OBSSourceAutoRelease source = obs_source_create(source_type, name, settings, nullptr);
	if (source) {
		transitions.emplace_back(source);
		auto n = QString::fromUtf8(name);
		QMetaObject::invokeMethod(this, [this, n]() { transition->addItem(n); });
	}
}

void CanvasDock::RemoveTransition(const char *transition_name)
{
	for (auto it = transitions.begin(); it != transitions.end(); ++it) {
		if (strcmp(transition_name, obs_source_get_name(it->Get())) == 0) {
			if (!obs_is_source_configurable(obs_source_get_id(it->Get()))) {
				return;
			}
			transitions.erase(it);
			break;
		}
	}
	auto name = QString::fromUtf8(transition_name);
	QMetaObject::invokeMethod(this, [this, name]() {
		auto pos = transition->findText(name);
		if (pos >= 0) {
			transition->removeItem(pos);
		}
	});
}

void CanvasDock::dragEnterEvent(QDragEnterEvent *event)
{
	if (event->mimeData()->hasFormat("application/x-obs-source-uuid")) {
		event->acceptProposedAction();
	}

	// refuse drops of our own widgets
	if (event->source() != nullptr) {
		event->setDropAction(Qt::IgnoreAction);
		return;
	}

	event->acceptProposedAction();
}

void CanvasDock::dragLeaveEvent(QDragLeaveEvent *event)
{
	event->accept();
}

void CanvasDock::dragMoveEvent(QDragMoveEvent *event)
{
	event->acceptProposedAction();
}

#ifdef _WIN32
static QString ReadWindowsURLFile(const QString &file)
{
	QSettings iniFile(file, QSettings::IniFormat);
	QVariant url = iniFile.value("InternetShortcut/URL");
	return url.toString();
}
#endif

static const char *textExtensions[] = {"txt", "log", nullptr};

static const char *imageExtensions[] = {"bmp", "gif", "jpeg", "jpg",
#ifdef _WIN32
					"jxr",
#endif
					"png", "tga", "webp", nullptr};

static const char *htmlExtensions[] = {"htm", "html", nullptr};

static const char *mediaExtensions[] = {
	"3ga",   "669",  "a52",  "aac",  "ac3",  "adt", "adts", "aif", "aifc", "aiff", "amb",  "amr", "aob",  "ape",   "au",
	"awb",   "caf",  "dts",  "flac", "it",   "kar", "m4a",  "m4b", "m4p",  "m5p",  "mid",  "mka", "mlp",  "mod",   "mpa",
	"mp1",   "mp2",  "mp3",  "mpc",  "mpga", "mus", "oga",  "ogg", "oma",  "opus", "qcp",  "ra",  "rmi",  "s3m",   "sid",
	"spx",   "tak",  "thd",  "tta",  "voc",  "vqf", "w64",  "wav", "wma",  "wv",   "xa",   "xm",  "3g2",  "3gp",   "3gp2",
	"3gpp",  "amv",  "asf",  "avi",  "bik",  "crf", "divx", "drc", "dv",   "evo",  "f4v",  "flv", "gvi",  "gxf",   "iso",
	"m1v",   "m2v",  "m2t",  "m2ts", "m4v",  "mkv", "mov",  "mp2", "mp2v", "mp4",  "mp4v", "mpe", "mpeg", "mpeg1", "mpeg2",
	"mpeg4", "mpg",  "mpv2", "mts",  "mtv",  "mxf", "mxg",  "nsv", "nuv",  "ogg",  "ogm",  "ogv", "ogx",  "ps",    "rec",
	"rm",    "rmvb", "rpl",  "thp",  "tod",  "ts",  "tts",  "txd", "vob",  "vro",  "webm", "wm",  "wmv",  "wtv",   nullptr};

void CanvasDock::dropEvent(QDropEvent *event)
{
	const QMimeData *mimeData = event->mimeData();

	if (mimeData->hasUrls()) {
		QList<QUrl> urls = mimeData->urls();

		for (int i = 0; i < urls.size(); i++) {
			QUrl url = urls[i];
			QString file = url.toLocalFile();
			QFileInfo fileInfo(file);

			if (!fileInfo.exists()) {
				ConfirmDropUrl(url.url());
				continue;
			}

#ifdef _WIN32
			if (fileInfo.suffix().compare("url", Qt::CaseInsensitive) == 0) {
				QString urlTarget = ReadWindowsURLFile(file);
				if (!urlTarget.isEmpty()) {
					ConfirmDropUrl(urlTarget);
				}
				continue;
			} else if (fileInfo.isShortcut()) {
				file = fileInfo.symLinkTarget();
				fileInfo = QFileInfo(file);
				if (!fileInfo.exists()) {
					continue;
				}
			}
#endif

			QString suffixQStr = fileInfo.suffix();
			QByteArray suffixArray = suffixQStr.toUtf8();
			const char *suffix = suffixArray.constData();
			bool found = false;

			const char **cmp;
			cmp = textExtensions;
			while (*cmp) {
				if (astrcmpi(*cmp, suffix) == 0) {
					OBSDataAutoRelease s = obs_data_create();
#ifdef _WIN32
					obs_data_set_bool(s, "read_from_file", true);
					obs_data_set_string(s, "file", file.toUtf8().constData());
					AddDropSource(s, "text_gdiplus", QUrl::fromLocalFile(file).fileName());
#else
					obs_data_set_bool(s, "from_file", true);
					obs_data_set_string(s, "text_file", file.toUtf8().constData());
					AddDropSource(s, "text_ft2_source", QUrl::fromLocalFile(file).fileName());
#endif
					found = true;
					break;
				}

				cmp++;
			}

			if (found) {
				continue;
			}

			cmp = htmlExtensions;
			while (*cmp) {
				if (astrcmpi(*cmp, suffix) == 0) {
					OBSDataAutoRelease s = obs_data_create();
					obs_data_set_bool(s, "is_local_file", true);
					obs_data_set_string(s, "local_file", file.toUtf8().constData());
					obs_data_set_int(s, "width", canvas_width);
					obs_data_set_int(s, "height", canvas_height);
					AddDropSource(s, "browser_source", QUrl::fromLocalFile(file).fileName());
					found = true;
					break;
				}

				cmp++;
			}

			if (found) {
				continue;
			}

			cmp = imageExtensions;
			while (*cmp) {
				if (astrcmpi(*cmp, suffix) == 0) {
					OBSDataAutoRelease s = obs_data_create();
					obs_data_set_string(s, "file", file.toUtf8().constData());
					AddDropSource(s, "image_source", QUrl::fromLocalFile(file).fileName());
					found = true;
					break;
				}

				cmp++;
			}

			if (found) {
				continue;
			}

			cmp = mediaExtensions;
			while (*cmp) {
				if (astrcmpi(*cmp, suffix) == 0) {
					OBSDataAutoRelease s = obs_data_create();
					obs_data_set_string(s, "local_file", file.toUtf8().constData());
					AddDropSource(s, "ffmpeg_source", QUrl::fromLocalFile(file).fileName());
					found = true;
					break;
				}

				cmp++;
			}

			if (found) {
				continue;
			}
		}
	} else if (mimeData->hasText()) {
		OBSDataAutoRelease s = obs_data_create();
		obs_data_set_string(settings, "text", mimeData->text().toUtf8().constData());
#ifdef _WIN32
		AddDropSource(s, "text_gdiplus");
#else
		AddDropSource(s, "text_ft2_source");
#endif
	} else if (event->mimeData()->hasFormat("application/x-obs-source-uuid")) {
		QString uuid = QString::fromUtf8(event->mimeData()->data("application/x-obs-source-uuid"));

		OBSSourceAutoRelease source = obs_get_source_by_uuid(uuid.toStdString().c_str());
		if (source && scene) {
			obs_scene_add(scene, source);
		}
		event->acceptProposedAction();
	}
}

void CanvasDock::ConfirmDropUrl(const QString &url)
{
	if (url.left(7).compare("http://", Qt::CaseInsensitive) != 0 && url.left(8).compare("https://", Qt::CaseInsensitive) != 0) {
		return;
	}

	activateWindow();

	QString msg = QString::fromUtf8(obs_frontend_get_locale_string("AddUrl.Text"));
	msg += "\n\n";
	msg += QString::fromUtf8(obs_frontend_get_locale_string("AddUrl.Text.Url")).arg(url);

	QMessageBox messageBox(this);
	messageBox.setWindowTitle(QString::fromUtf8(obs_frontend_get_locale_string("AddUrl.Title")));
	messageBox.setText(msg);

	QPushButton *yesButton =
		messageBox.addButton(QString::fromUtf8(obs_frontend_get_locale_string("Yes")), QMessageBox::YesRole);
	QPushButton *noButton = messageBox.addButton(QString::fromUtf8(obs_frontend_get_locale_string("No")), QMessageBox::NoRole);
	messageBox.setDefaultButton(yesButton);
	messageBox.setEscapeButton(noButton);
	messageBox.setIcon(QMessageBox::Question);
	messageBox.exec();

	if (messageBox.clickedButton() == yesButton) {
		AddDropURL(QUrl(url));
	}
}

void CanvasDock::AddDropSource(obs_data_t *data, const char *type, const QString &name)
{
	type = obs_get_latest_input_type_id(type);
	if (type == nullptr || !obs_source_get_display_name(type)) {
		return;
	}
	std::string baseName = name.toStdString();
	if (baseName.empty()) {
		baseName = obs_source_get_display_name(type);
	}

	std::string sourceName = baseName;
	OBSSourceAutoRelease s = nullptr;
	obs_source_t *created_source = nullptr;
	int i = 2;
	if (obs_get_source_output_flags(type) & OBS_SOURCE_REQUIRES_CANVAS) {
		while ((s = obs_canvas_get_source_by_name(canvas, sourceName.c_str()))) {
			sourceName = baseName + " (" + std::to_string(i++) + ")";
		}
		created_source = obs_scene_get_source(obs_canvas_scene_create(canvas, sourceName.c_str()));
	} else {
		while ((s = obs_get_source_by_name(sourceName.c_str()))) {
			sourceName = baseName + " (" + std::to_string(i++) + ")";
		}
		created_source = obs_source_create(type, sourceName.c_str(), data, nullptr);
	}
	if (scene && created_source) {
		obs_scene_add(scene, created_source);
	}
	obs_source_release(created_source);
}

void CanvasDock::AddDropURL(QUrl url)
{
	OBSDataAutoRelease s = obs_data_create();
	QUrlQuery query = QUrlQuery(url.query(QUrl::FullyEncoded));

	int cx = canvas_width;
	int cy = canvas_height;

	if (query.hasQueryItem("layer-width")) {
		cx = query.queryItemValue("layer-width").toInt();
	}
	if (query.hasQueryItem("layer-height")) {
		cy = query.queryItemValue("layer-height").toInt();
	}
	if (query.hasQueryItem("layer-css")) {
		// QUrl::FullyDecoded does NOT properly decode a
		// application/x-www-form-urlencoded space represented as '+'
		// Thus, this is manually filtered out before QUrl's
		// decoding kicks in again. This is to allow JavaScript's
		// default searchParams.append function to simply append css
		// to the query parameters, which is the intended usecase for this.
		QString fullyEncoded = query.queryItemValue("layer-css", QUrl::FullyEncoded);
		fullyEncoded = fullyEncoded.replace("+", "%20");
		QString decoded = QUrl::fromPercentEncoding(QByteArray::fromStdString(fullyEncoded.toUtf8().constData()));
		obs_data_set_string(s, "css", decoded.toUtf8().constData());
	}

	obs_data_set_int(s, "width", cx);
	obs_data_set_int(s, "height", cy);

	QString name = query.hasQueryItem("layer-name") ? query.queryItemValue("layer-name", QUrl::FullyDecoded) : url.host();

	query.removeQueryItem("layer-width");
	query.removeQueryItem("layer-height");
	query.removeQueryItem("layer-name");
	query.removeQueryItem("layer-css");
	url.setQuery(query);

	obs_data_set_string(s, "url", url.url().toUtf8().constData());
	AddDropSource(s, "browser_source", name);
}

// ------------------------------------------------------------------ the canvases, for the layers (src/obs/)
// Narrow functions so the OBS adapter can reach the plugin's canvases without including this dock.

static CanvasDock *canvas_dock_named(const char *name)
{
	const QString wanted = QString::fromUtf8(name);
	for (const auto &dock : canvas_docks) {
		if (wanted.compare(QString::fromUtf8(obs_canvas_get_name(dock->GetCanvas())), Qt::CaseInsensitive) == 0) {
			return dock;
		}
	}
	return nullptr;
}

obs_canvas_t *fiji_find_canvas(const char *name)
{
	auto dock = canvas_dock_named(name);
	return dock ? dock->GetCanvas() : nullptr;
}

QString fiji_canvas_program_scene(const char *canvas)
{
	auto dock = canvas_dock_named(canvas);
	return dock ? dock->GetProgramSceneName() : QString();
}

bool fiji_canvas_switch_scene(const char *canvas, const char *scene)
{
	auto dock = canvas_dock_named(canvas);
	if (!dock) {
		return false;
	}
	QMetaObject::invokeMethod(dock, "SwitchScene", Q_ARG(QString, QString::fromUtf8(scene)));
	return true;
}
