#include "transform-dock.hpp"

#include "../controller/transform-controller.hpp"
#include "icons.hpp"
#include "text.hpp"
#include "widgets/focus-scroll-spinbox.hpp"

#include <QCoreApplication>
#include <QGridLayout>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QToolBar>
#include <QVBoxLayout>

namespace fiji::view {

TransformDock::TransformDock(controller::TransformController &controller, QWidget *parent)
	: QFrame(parent),
	  controller_(controller)
{
	setObjectName("outerFrame");
	setFrameShape(QFrame::NoFrame);
	setFrameShadow(QFrame::Plain);
	setLineWidth(0);
	setProperty("class", QVariant(QCoreApplication::translate("OBSBasicTransform", "dialog-container", nullptr)));

	auto ml = new QVBoxLayout;
	setLayout(ml);

	auto scrollArea = new QScrollArea;
	scrollArea->setWidgetResizable(true);
	scrollArea->setLineWidth(0);
	scrollArea->setFrameShape(QFrame::NoFrame);
	ml->addWidget(scrollArea);

	transformWidget = new QWidget;
	transformWidget->setEnabled(false);
	transformWidget->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);

	scrollArea->setWidget(transformWidget);

	auto verticalLayout_3 = new QVBoxLayout(transformWidget);
	verticalLayout_3->setSpacing(0);
	verticalLayout_3->setObjectName("verticalLayout_3");
	verticalLayout_3->setContentsMargins(0, 0, 0, 0);
	transformWidget->setLayout(verticalLayout_3);

	sourceLabel = new QLabel(this);
	sourceLabel->setProperty("class", QVariant(QCoreApplication::translate("OBSBasicTransform", "subtitle", nullptr)));

	auto titleLayout = new QHBoxLayout;
	titleLayout->setContentsMargins(0, 0, 0, 0);
	titleLayout->addWidget(sourceLabel, 1, Qt::AlignLeft);

	//titleLayout->addWidget(new VisibilityCheckBox(this), 0, Qt::AlignRight);
	//titleLayout->addWidget(new LockedCheckBox(this), 0, Qt::AlignRight);

	verticalLayout_3->addLayout(titleLayout);

	auto c = this->palette().color(QPalette::Text);
	auto toolbar = new QToolBar;
	toolbar->setObjectName("transformToolBar");
	// OBS's theme icons where Qt has them, a drawn symbol otherwise
	auto icon = [c](const char *symbol, int themeIcon = -1) {
		const QIcon drawn = fiji::view::emojiIcon(QString::fromUtf8(symbol), c);
#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
		if (themeIcon >= 0) {
			return QIcon::fromTheme(QIcon::ThemeIcon(themeIcon), drawn);
		}
#else
		Q_UNUSED(themeIcon);
#endif
		return drawn;
	};
#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
	const int copyIcon = int(QIcon::ThemeIcon::EditCopy), pasteIcon = int(QIcon::ThemeIcon::EditPaste),
		  resetIcon = int(QIcon::ThemeIcon::SystemReboot), ccwIcon = int(QIcon::ThemeIcon::ObjectRotateLeft),
		  cwIcon = int(QIcon::ThemeIcon::ObjectRotateRight), turnIcon = int(QIcon::ThemeIcon::ViewRefresh),
		  fitIcon = int(QIcon::ThemeIcon::ZoomFitBest), stretchIcon = int(QIcon::ThemeIcon::ViewFullscreen);
#else
	const int copyIcon = -1, pasteIcon = -1, resetIcon = -1, ccwIcon = -1, cwIcon = -1, turnIcon = -1, fitIcon = -1,
		  stretchIcon = -1;
#endif
	toolbar->addAction(icon("⧉", copyIcon), fiji::view::obsText("Basic.MainMenu.Edit.Transform.CopyTransform"),
			   [this] { controller_.copy(); });
	pasteAction = toolbar->addAction(icon("📋", pasteIcon), fiji::view::obsText("Basic.MainMenu.Edit.Transform.PasteTransform"),
					 [this] { controller_.paste(); });
	pasteAction->setEnabled(controller_.canPaste());
	toolbar->addAction(icon("↺", resetIcon), fiji::view::obsText("Basic.MainMenu.Edit.Transform.ResetTransform"),
			   [this] { controller_.reset(); });
	toolbar->addSeparator();
	toolbar->addAction(icon("⭯", ccwIcon), fiji::view::obsText("Basic.MainMenu.Edit.Transform.Rotate90CCW"),
			   [this] { controller_.rotate(90.0f); });
	toolbar->addAction(icon("⭮", cwIcon), fiji::view::obsText("Basic.MainMenu.Edit.Transform.Rotate90CW"),
			   [this] { controller_.rotate(-90.0f); });
	toolbar->addAction(icon("⟳", turnIcon), fiji::view::obsText("Basic.MainMenu.Edit.Transform.Rotate180"),
			   [this] { controller_.rotate(180.0f); });
	toolbar->addSeparator();
	toolbar->addAction(icon("⇄"), fiji::view::obsText("Basic.MainMenu.Edit.Transform.FlipHorizontal"),
			   [this] { controller_.flip(true); });
	toolbar->addAction(icon("⇅"), fiji::view::obsText("Basic.MainMenu.Edit.Transform.FlipVertical"),
			   [this] { controller_.flip(false); });
	toolbar->addSeparator();
	toolbar->addAction(icon("⛶", fitIcon), fiji::view::obsText("Basic.MainMenu.Edit.Transform.FitToScreen"),
			   [this] { controller_.fitToScreen(false); });
	toolbar->addAction(icon("⤢", stretchIcon), fiji::view::obsText("Basic.MainMenu.Edit.Transform.StretchToScreen"),
			   [this] { controller_.fitToScreen(true); });
	toolbar->addAction(icon("✥"), fiji::view::obsText("Basic.MainMenu.Edit.Transform.CenterToScreen"),
			   [this] { controller_.center(true, true); });
	toolbar->addAction(icon("⬍"), fiji::view::obsText("Basic.MainMenu.Edit.Transform.VerticalCenter"),
			   [this] { controller_.center(false, true); });
	toolbar->addAction(icon("⬌"), fiji::view::obsText("Basic.MainMenu.Edit.Transform.HorizontalCenter"),
			   [this] { controller_.center(true, false); });

	verticalLayout_3->addWidget(toolbar);

	auto transformSettings = new QFrame(this);
	transformSettings->setObjectName("transformSettings");
	transformSettings->setFrameShape(QFrame::NoFrame);
	transformSettings->setFrameShadow(QFrame::Plain);
	transformSettings->setLineWidth(0);
	transformSettings->setProperty(
		"class", QVariant(QCoreApplication::translate("OBSBasicTransform", "dialog-container dialog-frame", nullptr)));

	auto gridLayout_2 = new QGridLayout(transformSettings);
	gridLayout_2->setObjectName("gridLayout_2");
	gridLayout_2->setHorizontalSpacing(8);
	gridLayout_2->setVerticalSpacing(2);
	gridLayout_2->setContentsMargins(0, 0, 0, 0);
	auto sizeWidthLabel = new QLabel(transformSettings);
	sizeWidthLabel->setObjectName("sizeWidthLabel");
	sizeWidthLabel->setAlignment(Qt::AlignRight | Qt::AlignTrailing | Qt::AlignVCenter);
	sizeWidthLabel->setText(fiji::view::obsText("Basic.TransformWindow.Width"));
	sizeWidthLabel->setAccessibleName(QCoreApplication::translate("OBSBasicTransform", "Width", nullptr));

	gridLayout_2->addWidget(sizeWidthLabel, 1, 2, 1, 1);

	auto positionXLabel = new QLabel(transformSettings);
	positionXLabel->setObjectName("positionXLabel");
	positionXLabel->setAlignment(Qt::AlignRight | Qt::AlignTrailing | Qt::AlignVCenter);
	positionXLabel->setText(QCoreApplication::translate("OBSBasicTransform", "X", nullptr));
	positionXLabel->setAccessibleName(
		QCoreApplication::translate("OBSBasicTransform", "Basic.TransformWindow.Accessible.PositionX", nullptr));

	gridLayout_2->addWidget(positionXLabel, 1, 0, 1, 1);

	sizeX = new FocusScrollDoubleSpinBox(transformSettings);
	sizeX->setObjectName("sizeX");
	sizeX->setMinimumSize(QSize(120, 0));
	sizeX->setMaximumSize(QSize(120, 16777215));
	sizeX->setDecimals(2);
	sizeX->setMinimum(-90001.000000000000000);
	sizeX->setMaximum(90001.000000000000000);
	sizeX->setSingleStep(1.000000000000000);
	sizeX->setSuffix(QCoreApplication::translate("OBSBasicTransform", " px", nullptr));
	sizeX->setAccessibleName(QCoreApplication::translate("OBSBasicTransform", "Width", nullptr));

	gridLayout_2->addWidget(sizeX, 1, 3, 1, 1);

	auto label_2 = new QLabel(transformSettings);
	label_2->setObjectName("label_2");
	label_2->setAccessibleName(QCoreApplication::translate("OBSBasicTransform", "Basic.TransformWindow.Rotation", nullptr));
	label_2->setText(QCoreApplication::translate("OBSBasicTransform", "Basic.TransformWindow.Rotation", nullptr));
	label_2->setProperty("class", QVariant(QCoreApplication::translate("OBSBasicTransform", "subtitle", nullptr)));

	gridLayout_2->addWidget(label_2, 0, 4, 1, 1);

	positionX = new FocusScrollDoubleSpinBox(transformSettings);
	positionX->setObjectName("positionX");
	positionX->setMinimumSize(QSize(120, 0));
	positionX->setMaximumSize(QSize(120, 16777215));
	positionX->setDecimals(2);
	positionX->setMinimum(-90001.000000000000000);
	positionX->setMaximum(90001.000000000000000);
	positionX->setSuffix(QCoreApplication::translate("OBSBasicTransform", " px", nullptr));
	positionX->setAccessibleName(QCoreApplication::translate("OBSBasicTransform", "Basic.TransformWindow.PositionX", nullptr));
	positionXLabel->setBuddy(positionX);

	gridLayout_2->addWidget(positionX, 1, 1, 1, 1);

	rotation = new FocusScrollDoubleSpinBox(transformSettings);
	rotation->setObjectName("rotation");
	QSizePolicy sizePolicy1(QSizePolicy::Policy::Maximum, QSizePolicy::Policy::Fixed);
	sizePolicy1.setHorizontalStretch(0);
	sizePolicy1.setVerticalStretch(0);
	sizePolicy1.setHeightForWidth(rotation->sizePolicy().hasHeightForWidth());
	rotation->setSizePolicy(sizePolicy1);
	rotation->setMinimumSize(QSize(120, 0));
	rotation->setMaximumSize(QSize(120, 16777215));
	rotation->setMinimum(-360.000000000000000);
	rotation->setMaximum(360.000000000000000);
	rotation->setSingleStep(0.100000000000000);
	rotation->setSuffix(QCoreApplication::translate("OBSBasicTransform", "\302\260", nullptr));
	rotation->setAccessibleName(QCoreApplication::translate("OBSBasicTransform", "Basic.TransformWindow.Rotation", nullptr));

	gridLayout_2->addWidget(rotation, 1, 4, 1, 1);

	auto label_3 = new QLabel(transformSettings);
	label_3->setObjectName("label_3");
	label_3->setAlignment(Qt::AlignLeading | Qt::AlignLeft | Qt::AlignVCenter);
	label_3->setText(QCoreApplication::translate("OBSBasicTransform", "Basic.TransformWindow.Size", nullptr));
	label_3->setProperty("class", QVariant(QCoreApplication::translate("OBSBasicTransform", "subtitle", nullptr)));
	label_3->setAccessibleName(QCoreApplication::translate("OBSBasicTransform", "Basic.TransformWindow.Size", nullptr));

	gridLayout_2->addWidget(label_3, 0, 2, 1, 2);

	auto label = new QLabel(transformSettings);
	label->setObjectName("label");
	label->setAlignment(Qt::AlignLeading | Qt::AlignLeft | Qt::AlignVCenter);
	label->setText(QCoreApplication::translate("OBSBasicTransform", "Basic.TransformWindow.Position", nullptr));
	label->setProperty("class", QVariant(QCoreApplication::translate("OBSBasicTransform", "subtitle", nullptr)));
	label->setAccessibleName(QCoreApplication::translate("OBSBasicTransform", "Basic.TransformWindow.Position", nullptr));

	gridLayout_2->addWidget(label, 0, 0, 1, 2);

	auto horizontalSpacer_3 = new QSpacerItem(0, 10, QSizePolicy::Policy::Expanding, QSizePolicy::Policy::Minimum);

	gridLayout_2->addItem(horizontalSpacer_3, 1, 6, 1, 1);

	auto positionYLabel = new QLabel(transformSettings);
	positionYLabel->setObjectName("positionYLabel");
	positionYLabel->setAlignment(Qt::AlignRight | Qt::AlignTrailing | Qt::AlignVCenter);
	positionYLabel->setText(QCoreApplication::translate("OBSBasicTransform", "Y", nullptr));
	positionYLabel->setAccessibleName(
		QCoreApplication::translate("OBSBasicTransform", "Basic.TransformWindow.Accessible.PositionY", nullptr));

	gridLayout_2->addWidget(positionYLabel, 2, 0, 1, 1);

	positionY = new FocusScrollDoubleSpinBox(transformSettings);
	positionY->setObjectName("positionY");
	positionY->setMinimumSize(QSize(120, 0));
	positionY->setMaximumSize(QSize(120, 16777215));
	positionY->setDecimals(2);
	positionY->setMinimum(-90001.000000000000000);
	positionY->setMaximum(90001.000000000000000);
	positionY->setSuffix(QCoreApplication::translate("OBSBasicTransform", " px", nullptr));
	positionY->setAccessibleName(QCoreApplication::translate("OBSBasicTransform", "Basic.TransformWindow.PositionY", nullptr));
	positionYLabel->setBuddy(positionY);

	gridLayout_2->addWidget(positionY, 2, 1, 1, 1);

	sizeY = new FocusScrollDoubleSpinBox(transformSettings);
	sizeY->setObjectName("sizeY");
	sizeY->setMinimumSize(QSize(120, 0));
	sizeY->setMaximumSize(QSize(120, 16777215));
	sizeY->setDecimals(2);
	sizeY->setMinimum(-90001.000000000000000);
	sizeY->setMaximum(90001.000000000000000);
	sizeY->setSingleStep(1.000000000000000);
	sizeY->setSuffix(QCoreApplication::translate("OBSBasicTransform", " px", nullptr));
	sizeY->setAccessibleName(QCoreApplication::translate("OBSBasicTransform", "Basic.TransformWindow.Height", nullptr));

	gridLayout_2->addWidget(sizeY, 2, 3, 1, 1);

	auto sizeHeightLabel = new QLabel(transformSettings);
	sizeHeightLabel->setObjectName("sizeHeightLabel");
	sizeHeightLabel->setAlignment(Qt::AlignRight | Qt::AlignTrailing | Qt::AlignVCenter);
	sizeHeightLabel->setText(QCoreApplication::translate("OBSBasicTransform", "Basic.TransformWindow.Height", nullptr));
	sizeHeightLabel->setAccessibleName(QCoreApplication::translate("OBSBasicTransform", "Height", nullptr));

	gridLayout_2->addWidget(sizeHeightLabel, 2, 2, 1, 1);

	auto alignmentWidget = new QFrame(transformSettings);
	alignmentWidget->setObjectName("alignmentWidget");
	alignmentWidget->setFrameShape(QFrame::NoFrame);
	alignmentWidget->setFrameShadow(QFrame::Plain);
	alignmentWidget->setLineWidth(0);
	auto alignmentLayout = new QVBoxLayout(alignmentWidget);
	alignmentLayout->setSpacing(0);
	alignmentLayout->setObjectName("alignmentLayout");
	alignmentLayout->setContentsMargins(0, 0, 0, 0);

	positionAlignment = new AlignmentSelector(this);
	positionAlignment->setAccessibleName(fiji::view::obsText("Basic.TransformWindow.Alignment"));
	alignmentLayout->addWidget(positionAlignment);
	positionAlignment->setAlignment(Qt::AlignTop | Qt::AlignLeft);

	gridLayout_2->addWidget(alignmentWidget, 1, 5, 1, 1);

	auto label_4 = new QLabel(transformSettings);
	label_4->setObjectName("label_4");
	label_4->setText(QCoreApplication::translate("OBSBasicTransform", "Basic.TransformWindow.Alignment", nullptr));
	label_4->setProperty("class", QVariant(QCoreApplication::translate("OBSBasicTransform", "subtitle", nullptr)));
	label_4->setAccessibleName(QCoreApplication::translate("OBSBasicTransform", "Basic.TransformWindow.Alignment", nullptr));

	gridLayout_2->addWidget(label_4, 0, 5, 1, 1);

	verticalLayout_3->addWidget(transformSettings);

	auto boundsSettings = new QFrame(this);
	boundsSettings->setObjectName("boundsSettings");
	boundsSettings->setFrameShape(QFrame::NoFrame);
	boundsSettings->setFrameShadow(QFrame::Plain);
	boundsSettings->setLineWidth(0);
	boundsSettings->setProperty(
		"class", QVariant(QCoreApplication::translate("OBSBasicTransform", "dialog-container dialog-frame", nullptr)));
	auto gridLayout_3 = new QGridLayout(boundsSettings);
	gridLayout_3->setObjectName("gridLayout_3");
	gridLayout_3->setHorizontalSpacing(8);
	gridLayout_3->setVerticalSpacing(2);
	gridLayout_3->setContentsMargins(0, 0, 0, 0);
	boundsType = new QComboBox(boundsSettings);
	for (const auto &key : fiji::model::boundsLocaleKeys()) {
		boundsType->addItem(fiji::view::obsText(key.toUtf8().constData())); // in OBS's order, as the item stores it
	}
	boundsType->setCurrentIndex(0);
	boundsType->setAccessibleName(
		QCoreApplication::translate("OBSBasicTransform", "Basic.TransformWindow.BoundsType", nullptr));

	gridLayout_3->addWidget(boundsType, 1, 0, 1, 3);

	auto horizontalSpacer_4 = new QSpacerItem(0, 10, QSizePolicy::Policy::Expanding, QSizePolicy::Policy::Minimum);

	gridLayout_3->addItem(horizontalSpacer_4, 0, 7, 4, 1);

	auto label_7 = new QLabel(boundsSettings);
	label_7->setObjectName("label_7");
	label_7->setText(QCoreApplication::translate("OBSBasicTransform", "Basic.TransformWindow.Bounds", nullptr));
	label_7->setProperty("class", QVariant(QCoreApplication::translate("OBSBasicTransform", "subtitle", nullptr)));
	label_7->setAccessibleName(QCoreApplication::translate("OBSBasicTransform", "Basic.TransformWindow.Bounds", nullptr));

	gridLayout_3->addWidget(label_7, 0, 0, 1, 3);

	auto alignmentWidget2 = new QFrame(boundsSettings);
	alignmentWidget2->setObjectName("alignmentWidget2");
	alignmentWidget2->setFrameShape(QFrame::NoFrame);
	alignmentWidget2->setFrameShadow(QFrame::Plain);
	alignmentWidget2->setLineWidth(0);
	auto boundsAlignmentLayout = new QVBoxLayout(alignmentWidget2);
	boundsAlignmentLayout->setObjectName("boundsAlignmentLayout");
	boundsAlignmentLayout->setContentsMargins(0, 0, 0, 0);

	boundsAlignment = new AlignmentSelector(this);
	boundsAlignment->setAccessibleName(
		fiji::view::obsText("Basic.TransformWindow.BoundsAlignment"));
	boundsAlignment->setEnabled(false);
	boundsAlignmentLayout->addWidget(boundsAlignment);
	boundsAlignment->setAlignment(Qt::AlignTop | Qt::AlignLeft);

	gridLayout_3->addWidget(alignmentWidget2, 1, 3, 1, 1);

	auto label_6 = new QLabel(boundsSettings);
	label_6->setObjectName("label_6");
	label_6->setText(QCoreApplication::translate("OBSBasicTransform", "Basic.TransformWindow.Alignment", nullptr));
	label_6->setProperty("class", QVariant(QCoreApplication::translate("OBSBasicTransform", "subtitle", nullptr)));
	label_6->setAccessibleName(QCoreApplication::translate("OBSBasicTransform", "Basic.TransformWindow.Alignment", nullptr));

	gridLayout_3->addWidget(label_6, 0, 3, 1, 1);

	auto boundsWidthLabel = new QLabel(boundsSettings);
	boundsWidthLabel->setObjectName("boundsWidthLabel");
	boundsWidthLabel->setAlignment(Qt::AlignRight | Qt::AlignTrailing | Qt::AlignVCenter);
	boundsWidthLabel->setText(QCoreApplication::translate("OBSBasicTransform", "Basic.TransformWindow.Width", nullptr));
	boundsWidthLabel->setAccessibleName(
		QCoreApplication::translate("OBSBasicTransform", "Basic.TransformWindow.BoundsWidth", nullptr));

	gridLayout_3->addWidget(boundsWidthLabel, 2, 0, 1, 1);

	auto boundsHeightLabel = new QLabel(boundsSettings);
	boundsHeightLabel->setObjectName("boundsHeightLabel");
	boundsHeightLabel->setAlignment(Qt::AlignRight | Qt::AlignTrailing | Qt::AlignVCenter);
	boundsHeightLabel->setText(QCoreApplication::translate("OBSBasicTransform", "Basic.TransformWindow.Height", nullptr));
	boundsHeightLabel->setAccessibleName(
		QCoreApplication::translate("OBSBasicTransform", "Basic.TransformWindow.BoundsHeight", nullptr));

	gridLayout_3->addWidget(boundsHeightLabel, 3, 0, 1, 1);

	boundsWidth = new FocusScrollDoubleSpinBox(boundsSettings);
	boundsWidth->setObjectName("boundsWidth");
	boundsWidth->setEnabled(false);
	boundsWidth->setMinimumSize(QSize(120, 0));
	boundsWidth->setMaximumSize(QSize(120, 16777215));
	boundsWidth->setDecimals(2);
	boundsWidth->setMinimum(1.000000000000000);
	boundsWidth->setMaximum(90001.000000000000000);
	boundsWidth->setSuffix(QCoreApplication::translate("OBSBasicTransform", " px", nullptr));
	boundsWidth->setAccessibleName(
		QCoreApplication::translate("OBSBasicTransform", "Basic.TransformWindow.BoundsWidth", nullptr));

	gridLayout_3->addWidget(boundsWidth, 2, 1, 1, 1);

	boundsHeight = new FocusScrollDoubleSpinBox(boundsSettings);
	boundsHeight->setObjectName("boundsHeight");
	boundsHeight->setEnabled(false);
	boundsHeight->setMinimumSize(QSize(120, 0));
	boundsHeight->setMaximumSize(QSize(120, 16777215));
	boundsHeight->setDecimals(2);
	boundsHeight->setMinimum(1.000000000000000);
	boundsHeight->setMaximum(90001.000000000000000);
	boundsHeight->setSuffix(QCoreApplication::translate("OBSBasicTransform", " px", nullptr));
	boundsHeight->setAccessibleName(
		QCoreApplication::translate("OBSBasicTransform", "Basic.TransformWindow.BoundsHeight", nullptr));

	gridLayout_3->addWidget(boundsHeight, 3, 1, 1, 1);

	cropToBounds = new QCheckBox(boundsSettings);
	cropToBounds->setObjectName("cropToBounds");
	cropToBounds->setEnabled(false);
	cropToBounds->setMaximumSize(QSize(100, 16777215));
	cropToBounds->setText(QCoreApplication::translate("OBSBasicTransform", "Basic.TransformWindow.CropToBounds", nullptr));
	cropToBounds->setProperty("class", QVariant(QString()));
	cropToBounds->setAccessibleName(
		QCoreApplication::translate("OBSBasicTransform", "Basic.TransformWindow.BoundsAlignment", nullptr));

	gridLayout_3->addWidget(cropToBounds, 2, 2, 1, 1);

	verticalLayout_3->addWidget(boundsSettings);

	auto cropSettings = new QFrame(this);
	cropSettings->setObjectName("cropSettings");
	cropSettings->setLineWidth(0);
	cropSettings->setProperty(
		"class", QVariant(QCoreApplication::translate("OBSBasicTransform", "dialog-container dialog-frame", nullptr)));
	auto gridLayout = new QGridLayout(cropSettings);
	gridLayout->setObjectName("gridLayout");
	gridLayout->setHorizontalSpacing(8);
	gridLayout->setVerticalSpacing(2);
	gridLayout->setContentsMargins(0, 0, 0, 0);
	auto cropLeftLabel = new QLabel(cropSettings);
	cropLeftLabel->setObjectName("cropLeftLabel");
	cropLeftLabel->setAlignment(Qt::AlignRight | Qt::AlignTrailing | Qt::AlignVCenter);
	cropLeftLabel->setText(QCoreApplication::translate("OBSBasicTransform", "Left", nullptr));
	cropLeftLabel->setAccessibleName(
		QCoreApplication::translate("OBSBasicTransform", "Basic.TransformWindow.CropLeft", nullptr));

	gridLayout->addWidget(cropLeftLabel, 1, 0, 1, 1);

	auto cropRightLabel = new QLabel(cropSettings);
	cropRightLabel->setObjectName("cropRightLabel");
	cropRightLabel->setAlignment(Qt::AlignRight | Qt::AlignTrailing | Qt::AlignVCenter);
	cropRightLabel->setText(QCoreApplication::translate("OBSBasicTransform", "Right", nullptr));
	cropRightLabel->setAccessibleName(fiji::view::obsText("Basic.TransformWindow.CropRight"));

	gridLayout->addWidget(cropRightLabel, 1, 2, 1, 1);

	cropBottom = new FocusScrollSpinBox(cropSettings);
	cropBottom->setObjectName("cropBottom");
	sizePolicy1.setHeightForWidth(cropBottom->sizePolicy().hasHeightForWidth());
	cropBottom->setSizePolicy(sizePolicy1);
	cropBottom->setMinimumSize(QSize(120, 0));
	cropBottom->setMaximumSize(QSize(120, 16777215));
	cropBottom->setMaximum(100000);
	cropBottom->setSuffix(QCoreApplication::translate("OBSBasicTransform", " px", nullptr));
	cropBottom->setAccessibleName(
		QCoreApplication::translate("OBSBasicTransform", "Basic.TransformWindow.CropBottom", nullptr));

	gridLayout->addWidget(cropBottom, 2, 3, 1, 1);

	auto horizontalSpacer_2 = new QSpacerItem(40, 20, QSizePolicy::Policy::Expanding, QSizePolicy::Policy::Minimum);

	gridLayout->addItem(horizontalSpacer_2, 1, 4, 1, 1);

	cropRight = new FocusScrollSpinBox(cropSettings);
	cropRight->setObjectName("cropRight");
	sizePolicy1.setHeightForWidth(cropRight->sizePolicy().hasHeightForWidth());
	cropRight->setSizePolicy(sizePolicy1);
	cropRight->setMinimumSize(QSize(120, 0));
	cropRight->setMaximumSize(QSize(120, 16777215));
	cropRight->setMaximum(100000);
	cropRight->setSuffix(QCoreApplication::translate("OBSBasicTransform", " px", nullptr));
	cropRight->setAccessibleName(QCoreApplication::translate("OBSBasicTransform", "Basic.TransformWindow.CropRight", nullptr));

	gridLayout->addWidget(cropRight, 1, 3, 1, 1);

	cropLeft = new FocusScrollSpinBox(cropSettings);
	cropLeft->setObjectName("cropLeft");
	sizePolicy1.setHeightForWidth(cropLeft->sizePolicy().hasHeightForWidth());
	cropLeft->setSizePolicy(sizePolicy1);
	cropLeft->setMinimumSize(QSize(120, 0));
	cropLeft->setMaximumSize(QSize(120, 16777215));
	cropLeft->setMaximum(100000);
	cropLeft->setSuffix(QCoreApplication::translate("OBSBasicTransform", " px", nullptr));
	cropLeft->setAccessibleName(QCoreApplication::translate("OBSBasicTransform", "Basic.TransformWindow.CropLeft", nullptr));

	gridLayout->addWidget(cropLeft, 1, 1, 1, 1);

	auto cropTopLabel = new QLabel(cropSettings);
	cropTopLabel->setObjectName("cropTopLabel");
	cropTopLabel->setAlignment(Qt::AlignRight | Qt::AlignTrailing | Qt::AlignVCenter);
	cropTopLabel->setText(QCoreApplication::translate("OBSBasicTransform", "Top", nullptr));
	cropTopLabel->setAccessibleName(fiji::view::obsText("Basic.TransformWindow.CropTop"));

	gridLayout->addWidget(cropTopLabel, 2, 0, 1, 1);

	cropTop = new FocusScrollSpinBox(cropSettings);
	cropTop->setObjectName("cropTop");
	sizePolicy1.setHeightForWidth(cropTop->sizePolicy().hasHeightForWidth());
	cropTop->setSizePolicy(sizePolicy1);
	cropTop->setMinimumSize(QSize(120, 0));
	cropTop->setMaximumSize(QSize(120, 16777215));
	cropTop->setMaximum(100000);
	cropTop->setSuffix(QCoreApplication::translate("OBSBasicTransform", " px", nullptr));
	cropTop->setAccessibleName(QCoreApplication::translate("OBSBasicTransform", "Basic.TransformWindow.CropTop", nullptr));

	gridLayout->addWidget(cropTop, 2, 1, 1, 1);

	auto label_8 = new QLabel(cropSettings);
	label_8->setObjectName("label_8");
	label_8->setText(QCoreApplication::translate("OBSBasicTransform", "Basic.TransformWindow.Crop", nullptr));
	label_8->setProperty("class", QVariant(QCoreApplication::translate("OBSBasicTransform", "subtitle", nullptr)));
	label_8->setAccessibleName(QCoreApplication::translate("OBSBasicTransform", "Basic.TransformWindow.Crop", nullptr));

	gridLayout->addWidget(label_8, 0, 0, 1, 1);

	auto cropBottomLabel = new QLabel(cropSettings);
	cropBottomLabel->setObjectName("cropBottomLabel");
	cropBottomLabel->setAlignment(Qt::AlignRight | Qt::AlignTrailing | Qt::AlignVCenter);
	cropBottomLabel->setText(QCoreApplication::translate("OBSBasicTransform", "Bottom", nullptr));
	cropBottomLabel->setAccessibleName(fiji::view::obsText("Basic.TransformWindow.CropBottom"));

	gridLayout->addWidget(cropBottomLabel, 2, 2, 1, 1);

	verticalLayout_3->addWidget(cropSettings);

	auto transitionSettings = new QFrame(this);
	auto transitionGridLayout = new QGridLayout(transitionSettings);
	transitionGridLayout->setHorizontalSpacing(8);
	transitionGridLayout->setVerticalSpacing(2);
	transitionGridLayout->setContentsMargins(0, 0, 0, 0);

	auto transitionLabel = new QLabel(transitionSettings);
	transitionLabel->setProperty("class", QVariant(QCoreApplication::translate("OBSBasicTransform", "subtitle", nullptr)));
	transitionLabel->setText(fiji::view::obsText("Transition"));
	transitionGridLayout->addWidget(transitionLabel, 0, 0, 1, 2);

	auto transitionDurationLabel = new QLabel(transitionSettings);
	transitionDurationLabel->setText(fiji::view::obsText("Basic.TransitionDuration"));
	transitionGridLayout->addWidget(transitionDurationLabel, 0, 3, 1, 1);

	auto showTransitionLabel = new QLabel(transitionSettings);
	showTransitionLabel->setAlignment(Qt::AlignRight | Qt::AlignTrailing | Qt::AlignVCenter);
	showTransitionLabel->setText(fiji::view::obsText("Show"));
	transitionGridLayout->addWidget(showTransitionLabel, 1, 0, 1, 1);

	showTransition = new QComboBox(transitionSettings);
	showTransition->setMinimumSize(QSize(150, 0));
	connect(showTransition, &QComboBox::currentIndexChanged, this, [this]() {
		if (!ignoreItemChange) {
			controller_.setTransition(true, showTransition->currentData().toString());
		}
	});
	transitionGridLayout->addWidget(showTransition, 1, 1);

	auto showTransitionProps = new QPushButton(transitionSettings);
	showTransitionProps->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Maximum);
	showTransitionProps->setIcon(QIcon(":/settings/images/settings/general.svg"));
	showTransitionProps->setProperty("themeID", "propertiesIconSmall");
	showTransitionProps->setProperty("class", "icon-gear");
	showTransitionProps->setProperty("toolButton", true);
	showTransitionProps->setFlat(false);
	connect(showTransitionProps, &QPushButton::clicked, this, [this] { controller_.openTransitionProperties(true); });
	transitionGridLayout->addWidget(showTransitionProps, 1, 2, 1, 1);

	showTransitionDuration = new FocusScrollSpinBox(transitionSettings);
	showTransitionDuration->setMinimum(50);
	showTransitionDuration->setSuffix(" ms");
	showTransitionDuration->setMaximum(20000);
	showTransitionDuration->setSingleStep(50);
	connect(showTransitionDuration, &QSpinBox::valueChanged, this, [this](int ms) {
		if (!ignoreItemChange) {
			controller_.setTransitionDuration(true, ms);
		}
	});
	transitionGridLayout->addWidget(showTransitionDuration, 1, 3, 1, 1);

	auto hideTransitionLabel = new QLabel(transitionSettings);
	hideTransitionLabel->setAlignment(Qt::AlignRight | Qt::AlignTrailing | Qt::AlignVCenter);
	hideTransitionLabel->setText(fiji::view::obsText("Hide"));
	transitionGridLayout->addWidget(hideTransitionLabel, 2, 0, 1, 1);

	hideTransition = new QComboBox(transitionSettings);
	hideTransition->setMinimumSize(QSize(150, 0));
	connect(hideTransition, &QComboBox::currentIndexChanged, this, [this]() {
		if (!ignoreItemChange) {
			controller_.setTransition(false, hideTransition->currentData().toString());
		}
	});
	transitionGridLayout->addWidget(hideTransition, 2, 1, 1, 1);

	auto hideTransitionProps = new QPushButton(transitionSettings);
	hideTransitionProps->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Maximum);
	hideTransitionProps->setIcon(QIcon(":/settings/images/settings/general.svg"));
	hideTransitionProps->setProperty("themeID", "propertiesIconSmall");
	hideTransitionProps->setProperty("class", "icon-gear");
	hideTransitionProps->setProperty("toolButton", true);
	hideTransitionProps->setFlat(false);
	connect(hideTransitionProps, &QPushButton::clicked, this, [this] { controller_.openTransitionProperties(false); });
	transitionGridLayout->addWidget(hideTransitionProps, 2, 2, 1, 1);

	hideTransitionDuration = new FocusScrollSpinBox(transitionSettings);
	hideTransitionDuration->setMinimum(50);
	hideTransitionDuration->setSuffix(" ms");
	hideTransitionDuration->setMaximum(20000);
	hideTransitionDuration->setSingleStep(50);
	connect(hideTransitionDuration, &QSpinBox::valueChanged, this, [this](int ms) {
		if (!ignoreItemChange) {
			controller_.setTransitionDuration(false, ms);
		}
	});
	transitionGridLayout->addWidget(hideTransitionDuration, 2, 3, 1, 1);

	auto horizontalSpacer_5 = new QSpacerItem(0, 10, QSizePolicy::Policy::Expanding, QSizePolicy::Policy::Minimum);

	transitionGridLayout->addItem(horizontalSpacer_5, 0, 4, 3, 1);

	verticalLayout_3->addWidget(transitionSettings);
	setTabOrder(positionX, positionY);
	setTabOrder(positionY, sizeX);
	setTabOrder(sizeX, sizeY);
	setTabOrder(sizeY, rotation);
	setTabOrder(rotation, positionAlignment);
	setTabOrder(positionAlignment, boundsType);
	setTabOrder(boundsType, boundsAlignment);
	setTabOrder(boundsAlignment, boundsWidth);
	setTabOrder(boundsWidth, boundsHeight);
	setTabOrder(boundsHeight, cropToBounds);
	setTabOrder(cropToBounds, cropLeft);
	setTabOrder(cropLeft, cropRight);
	setTabOrder(cropRight, cropTop);
	setTabOrder(cropTop, cropBottom);

	connect(positionX, &QDoubleSpinBox::valueChanged, this, [this]() { onControlChanged(); });
	connect(positionY, &QDoubleSpinBox::valueChanged, this, [this]() { onControlChanged(); });
	connect(rotation, &QDoubleSpinBox::valueChanged, this, [this]() { onControlChanged(); });
	connect(sizeX, &QDoubleSpinBox::valueChanged, this, [this]() { onControlChanged(); });
	connect(sizeY, &QDoubleSpinBox::valueChanged, this, [this]() { onControlChanged(); });
	connect(positionAlignment, &AlignmentSelector::currentIndexChanged, this, [this](int index) { onAlignChanged(index); });
	connect(boundsType, &QComboBox::currentIndexChanged, this, [this](int index) { onBoundsType(index); });
	connect(boundsAlignment, &AlignmentSelector::currentIndexChanged, this, [this]() { onControlChanged(); });
	connect(boundsWidth, &QDoubleSpinBox::valueChanged, this, [this]() { onControlChanged(); });
	connect(boundsHeight, &QDoubleSpinBox::valueChanged, this, [this]() { onControlChanged(); });
	connect(cropLeft, &QSpinBox::valueChanged, this, [this]() { onCropChanged(); });
	connect(cropRight, &QSpinBox::valueChanged, this, [this]() { onCropChanged(); });
	connect(cropTop, &QSpinBox::valueChanged, this, [this]() { onCropChanged(); });
	connect(cropBottom, &QSpinBox::valueChanged, this, [this]() { onCropChanged(); });
#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
	connect(cropToBounds, &QCheckBox::checkStateChanged, this, [this]() { onControlChanged(); });
#else
	connect(cropToBounds, &QCheckBox::stateChanged, this, [this]() { onControlChanged(); });
#endif

	connect(&controller_, &controller::TransformController::itemChanged, this, &TransformDock::onItemChanged);
	connect(&controller_, &controller::TransformController::transformChanged, this, &TransformDock::refreshControls);
	connect(&controller_, &controller::TransformController::lockChanged, this,
		[this](bool locked) { transformWidget->setEnabled(controller_.hasItem() && !locked); });
	connect(&controller_, &controller::TransformController::pasteAvailable, pasteAction, &QAction::setEnabled);
	onItemChanged();
}

void TransformDock::onItemChanged()
{
	if (!controller_.hasItem()) {
		sourceLabel->setText(QString());
		transformWidget->setEnabled(false);
		return;
	}
	sourceLabel->setText(controller_.title());
	{
		const QSignalBlocker showBlocker(showTransition);
		const QSignalBlocker hideBlocker(hideTransition);
		showTransition->clear();
		hideTransition->clear();
		showTransition->addItem(fiji::view::obsText("None"), QString());
		hideTransition->addItem(fiji::view::obsText("None"), QString());
		for (const auto &type : controller_.transitionTypes()) {
			showTransition->addItem(type.displayName, type.id);
			hideTransition->addItem(type.displayName, type.id);
		}
		refreshControls();
	}
	transformWidget->setEnabled(!controller_.locked());
}

model::ItemTransform TransformDock::controls() const
{
	model::ItemTransform t;
	t.posX = positionX->value();
	t.posY = positionY->value();
	t.rotation = rotation->value();
	t.width = sizeX->value();
	t.height = sizeY->value();
	t.alignIndex = positionAlignment->currentIndex();
	t.bounds = model::Bounds(boundsType->currentIndex());
	t.boundsAlignIndex = boundsAlignment->currentIndex();
	t.boundsWidth = boundsWidth->value();
	t.boundsHeight = boundsHeight->value();
	t.cropToBounds = cropToBounds->isChecked();
	return t;
}

void TransformDock::showPositionAndSize(const model::ItemTransform &t)
{
	const bool previous = ignoreItemChange;
	ignoreItemChange = true;
	positionX->setValue(t.posX);
	positionY->setValue(t.posY);
	sizeX->setValue(t.width);
	sizeY->setValue(t.height);
	boundsWidth->setValue(t.boundsWidth);
	boundsHeight->setValue(t.boundsHeight);
	ignoreItemChange = previous;
}

void TransformDock::refreshControls()
{
	if (!controller_.hasItem()) {
		return;
	}
	const auto t = controller_.read();
	ignoreItemChange = true;
	positionX->setValue(t.posX);
	positionY->setValue(t.posY);
	rotation->setValue(t.rotation);
	sizeX->setValue(t.width);
	sizeY->setValue(t.height);
	positionAlignment->setCurrentIndex(t.alignIndex);
	sizeX->setEnabled(t.sizeKnown);
	sizeY->setEnabled(t.sizeKnown);
	boundsType->setCurrentIndex(int(t.bounds));
	boundsAlignment->setCurrentIndex(t.boundsAlignIndex);
	boundsWidth->setValue(t.boundsWidth);
	boundsHeight->setValue(t.boundsHeight);
	cropToBounds->setChecked(t.cropToBounds);
	cropLeft->setValue(t.cropLeft);
	cropRight->setValue(t.cropRight);
	cropTop->setValue(t.cropTop);
	cropBottom->setValue(t.cropBottom);
	const int show = showTransition->findData(t.showTransition);
	showTransition->setCurrentIndex(show >= 0 ? show : 0);
	if (!t.showTransition.isEmpty()) {
		showTransitionDuration->setValue(t.showDuration);
	}
	const int hide = hideTransition->findData(t.hideTransition);
	hideTransition->setCurrentIndex(hide >= 0 ? hide : 0);
	if (!t.hideTransition.isEmpty()) {
		hideTransitionDuration->setValue(t.hideDuration);
	}
	ignoreItemChange = false;
}

void TransformDock::onAlignChanged(int index)
{
	if (!controller_.hasItem() || ignoreItemChange) {
		return;
	}
	const auto t = controller_.realigned(controls(), index);
	showPositionAndSize(t);
	onControlChanged();
}

void TransformDock::onBoundsType(int index)
{
	if (index == -1) {
		return;
	}
	const auto type = model::Bounds(index);
	const auto enabled = model::boundsControls(type);
	boundsAlignment->setEnabled(enabled.alignment);
	boundsWidth->setEnabled(enabled.size);
	boundsHeight->setEnabled(enabled.size);
	cropToBounds->setEnabled(enabled.cropToBounds);
	if (!ignoreItemChange && controller_.hasItem()) {
		showPositionAndSize(controller_.rebounded(controls(), type));
	}
	onControlChanged();
}

void TransformDock::onControlChanged()
{
	if (!ignoreItemChange && controller_.hasItem()) {
		controller_.apply(controls());
	}
}

void TransformDock::onCropChanged()
{
	if (!ignoreItemChange && controller_.hasItem()) {
		controller_.applyCrop(cropLeft->value(), cropRight->value(), cropTop->value(), cropBottom->value());
	}
}

} // namespace fiji::view
