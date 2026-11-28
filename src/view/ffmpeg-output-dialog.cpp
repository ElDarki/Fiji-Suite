#include "ffmpeg-output-dialog.hpp"
#include "text.hpp"
#include "../controller/settings-controller.hpp"
#include <QCheckBox>
#include <QComboBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QVBoxLayout>
#include <QCompleter>
#include <QLabel>
#include <QSpinBox>
#include <QScrollArea>
#include "widgets/focus-scroll-spinbox.hpp"

FfmpegOutputDialog::FfmpegOutputDialog(QDialog *parent, fiji::controller::SettingsController &catalog, QStringList _otherNames,
				       fiji::model::Data settings)
	: QDialog(parent),
	  catalog_(catalog),
	  otherNames(_otherNames)
{
	if (settings) {
		outputName = settings.getString("name");
		saveFile = settings.getBool("save_file");
		path = settings.getString("directory");
		extension = settings.getString("extension").toStdString();
		filenameFormat = settings.getString("format");
		allowSpaces = settings.getBool("allow_spaces");
		url = settings.getString("url");
		formatName = settings.getString("format_name").toStdString();
		mimeType = settings.getString("format_mime_type").toStdString();
		muxCustom = settings.getString("muxer_settings");
		gopSize = settings.getInt("gop_size");
		rescale = settings.getBool("rescale");
		scaleWidth = settings.getInt("scale_width");
		scaleHeight = settings.getInt("scale_height");
		vBitrate = settings.getInt("video_bitrate");
		vEncoder = settings.getString("video_encoder").toStdString();
		vEncoderId = settings.getInt("video_encoder_id");
		vEncCustom = settings.getString("video_settings");
		aBitrate = settings.getInt("audio_bitrate");
		aEncoder = settings.getString("audio_encoder").toStdString();
		aEncoderId = settings.getInt("audio_encoder_id");
		aEncCustom = settings.getString("audio_settings");
		aMixes = settings.getInt("audio_mixes");

		setWindowTitle(fiji::view::moduleText("EditFfmpegOutputWindowTitle"));
	} else {
		outputName = fiji::view::moduleText("FfmpegOutput");
		setWindowTitle(fiji::view::moduleText("NewFfmpegOutputWindowTitle"));
	}

	auto pageLayout = new QVBoxLayout;
	setModal(true);
	setContentsMargins(0, 0, 0, 0);
	setMinimumSize(400, 120);

	auto confirmButton =
		new QPushButton(fiji::view::moduleText(settings ? "SaveFfmpegOutput" : "CreateFfmpegOutput"));
	confirmButton->setEnabled(false);

	auto formLayout = new QFormLayout;
	formLayout->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
	formLayout->setLabelAlignment(Qt::AlignRight | Qt::AlignTrailing | Qt::AlignVCenter);
	formLayout->setSpacing(12);

	auto filenameFormatEdit = new QLineEdit;
	auto nameField = new QLineEdit;
	nameField->setText(outputName);
	connect(nameField, &QLineEdit::textEdited, [this, nameField, confirmButton, filenameFormatEdit] {
		auto oldName = outputName;
		outputName = nameField->text();
		auto spec = fiji::view::obsText("FilenameFormatting.completer")
				    .split(QRegularExpression("\n"))
				    .first();
		if (filenameFormat.isEmpty() || filenameFormat == spec || filenameFormat == spec + " " + oldName) {
			filenameFormat = spec + " " + outputName;
			filenameFormatEdit->setText(filenameFormat);
		}
		validateOutputs(confirmButton);
	});
	formLayout->addRow(fiji::view::moduleText("OutputName"), nameField);

	auto advOutFFType = new QComboBox;
	advOutFFType->addItem(
		fiji::view::obsText("Basic.Settings.Output.Adv.FFmpeg.Type.RecordToFile"));
	advOutFFType->addItem(fiji::view::obsText("Basic.Settings.Output.Adv.FFmpeg.Type.URL"));

	formLayout->addRow(fiji::view::obsText("Basic.Settings.Output.Adv.FFmpeg.Type"),
			   advOutFFType);

	auto advOutFFURL = new QLineEdit;
	advOutFFURL->setText(url);
	connect(advOutFFURL, &QLineEdit::textEdited, [this, advOutFFURL, confirmButton] {
		url = advOutFFURL->text();
		validateOutputs(confirmButton);
	});
	formLayout->addRow(fiji::view::obsText("Basic.Settings.Output.Adv.FFmpeg.SavePathURL"),
			   advOutFFURL);
	formLayout->setRowVisible(advOutFFURL, !saveFile);

	QLayout *recordPathLayout = new QHBoxLayout();
	auto advOutFFRecPath = new QLineEdit();
	advOutFFRecPath->setText(path);
	advOutFFRecPath->setReadOnly(true);

	auto advOutFFPathBrowse = new QPushButton(fiji::view::obsText("Browse"));
	advOutFFPathBrowse->setProperty("themeID", "settingsButtons");
	connect(advOutFFPathBrowse, &QPushButton::clicked, [this, advOutFFRecPath, confirmButton] {
		const QString dir = QFileDialog::getExistingDirectory(
			this, fiji::view::obsText("Basic.Settings.Output.Simple.SavePath"),
			advOutFFRecPath->text(), QFileDialog::ShowDirsOnly | QFileDialog::DontResolveSymlinks);
		if (dir.isEmpty()) {
			return;
		}
		advOutFFRecPath->setText(dir);
		path = dir;
		validateOutputs(confirmButton);
	});

	recordPathLayout->addWidget(advOutFFRecPath);
	recordPathLayout->addWidget(advOutFFPathBrowse);

	formLayout->addRow(fiji::view::obsText("Basic.Settings.Output.Adv.FFmpeg.SavePathURL"),
			   recordPathLayout);

	formLayout->setRowVisible(recordPathLayout, saveFile);

	QStringList specList =
		fiji::view::obsText("FilenameFormatting.completer").split(QRegularExpression("\n"));
	if (filenameFormat.isEmpty()) {
		filenameFormat = specList.first() + " " + outputName;
	}

	filenameFormatEdit->setText(filenameFormat);

	QCompleter *specCompleter = new QCompleter(specList);
	specCompleter->setCaseSensitivity(Qt::CaseSensitive);
	specCompleter->setFilterMode(Qt::MatchContains);
	filenameFormatEdit->setCompleter(specCompleter);
	filenameFormatEdit->setToolTip(fiji::view::obsText("FilenameFormatting.TT"));

	connect(filenameFormatEdit, &QLineEdit::textEdited, [this, filenameFormatEdit, confirmButton](const QString &text) {
		QString safeStr = text;

#ifdef __APPLE__
		safeStr.replace(QRegularExpression("[:]"), "");
#elif defined(_WIN32)
	safeStr.replace(QRegularExpression("[<>:\"\\|\\?\\*]"), "");
#else
		// TODO: Add filtering for other platforms
#endif
		if (text != safeStr)
			filenameFormatEdit->setText(safeStr);
		filenameFormat = safeStr;
		validateOutputs(confirmButton);
	});

	formLayout->addRow(fiji::view::obsText("Basic.Settings.Output.Adv.Recording.Filename"),
			   filenameFormatEdit);

	formLayout->setRowVisible(filenameFormatEdit, saveFile);

	auto advOutFFNoSpace = new QCheckBox;
	advOutFFNoSpace->setText(fiji::view::obsText("Basic.Settings.Output.NoSpaceFileName"));
	formLayout->addRow(fiji::view::obsText("Basic.Settings.Output.Adv.FFmpeg.SavePathURL"),
			   advOutFFNoSpace);

	connect(advOutFFType, &QComboBox::currentIndexChanged,
		[this, advOutFFType, advOutFFNoSpace, advOutFFURL, formLayout, recordPathLayout, filenameFormatEdit,
		 confirmButton] {
			saveFile = advOutFFType->currentIndex() == 0;
			formLayout->setRowVisible(advOutFFNoSpace, saveFile);
			formLayout->setRowVisible(advOutFFURL, !saveFile);
			formLayout->setRowVisible(recordPathLayout, saveFile);
			formLayout->setRowVisible(filenameFormatEdit, saveFile);
			validateOutputs(confirmButton);
		});
	advOutFFType->setCurrentIndex(saveFile ? 0 : 1);

	auto advOutFFFormat = new QComboBox(this);
	advOutFFFormat->blockSignals(true);
	// the formats libavformat offers; each item holds its index in formats_
	formats_ = catalog_.ffmpegFormats();
	for (int i = 0; i < formats_.size(); i++) {
		const auto &format = formats_[i];
		QString itemText = format.name;
		if (format.audio ^ format.video) {
			itemText += QString(" (%1)").arg(format.audio ? fiji::view::obsText("Basic.Settings.Output.Adv.FFmpeg.FormatAudio")
							     : fiji::view::obsText("Basic.Settings.Output.Adv.FFmpeg.FormatVideo"));
		}
		advOutFFFormat->addItem(itemText, i);
	}
	advOutFFFormat->model()->sort(0);
	advOutFFFormat->insertItem(0, fiji::view::obsText("Basic.Settings.Output.Adv.FFmpeg.FormatDefault"));
	formLayout->addRow(fiji::view::obsText("Basic.Settings.Output.Adv.FFmpeg.Format"), advOutFFFormat);

	auto advOutFFFormatDesc = new QLabel;
	advOutFFFormatDesc->setObjectName("advOutFFFormatDesc");
	formLayout->addRow(fiji::view::obsText("Basic.Settings.Output.Adv.FFmpeg.FormatDesc"), advOutFFFormatDesc);
	advOutFFFormat->blockSignals(false);

	auto advOutFFAEncoder = new QComboBox;
	auto advOutFFVEncoder = new QComboBox;

	connect(advOutFFFormat, &QComboBox::currentIndexChanged,
		[this, advOutFFFormat, advOutFFFormatDesc, advOutFFAEncoder, advOutFFVEncoder, confirmButton](int index) {
			const QVariant v = advOutFFFormat->itemData(index);
			advOutFFAEncoder->blockSignals(true);
			advOutFFVEncoder->blockSignals(true);
			advOutFFAEncoder->clear();
			advOutFFVEncoder->clear();
			if (v.isNull()) {
				advOutFFFormatDesc->clear();
				advOutFFAEncoder->blockSignals(false);
				advOutFFVEncoder->blockSignals(false);
				validateOutputs(confirmButton);
				return;
			}
			const auto format = formats_.value(v.toInt());
			formatName = format.name.toStdString();
			mimeType = format.mimeType.toStdString();
			extension = format.firstExtension().toStdString();
			advOutFFFormatDesc->setText(format.longName);

			QString defaultAudioCodecName, defaultVideoCodecName, currentAudioCodecName, currentVideoCodecName;
			int defaultAudioId = 0, defaultVideoId = 0;
			const QString defaultMark =
				QString(" (%1)").arg(fiji::view::obsText("Basic.Settings.Output.Adv.FFmpeg.AVEncoderDefault"));
			for (const auto &codec : catalog_.ffmpegEncoders(format.name, ignoreCompat)) {
				QString codecName = codec.label();
				if (codec.isDefault) {
					codecName += defaultMark;
					(codec.video ? defaultVideoCodecName : defaultAudioCodecName) = codecName;
					(codec.video ? defaultVideoId : defaultAudioId) = codec.id;
				}
				const std::string &current = codec.video ? vEncoder : aEncoder;
				QString &currentName = codec.video ? currentVideoCodecName : currentAudioCodecName;
				if (currentName.isEmpty() && !current.empty() && current == codec.name.toStdString()) {
					currentName = codecName;
				}
				(codec.video ? advOutFFVEncoder : advOutFFAEncoder)
					->addItem(codecName, QVariant::fromValue(std::tuple<std::string, int>(codec.name.toStdString(), codec.id)));
			}
			advOutFFAEncoder->model()->sort(0);
			advOutFFVEncoder->model()->sort(0);
			advOutFFAEncoder->insertItem(0, fiji::view::obsText("Basic.Settings.Output.Adv.FFmpeg.AVEncoderDisable"), QVariant());
			advOutFFVEncoder->insertItem(0, fiji::view::obsText("Basic.Settings.Output.Adv.FFmpeg.AVEncoderDisable"), QVariant());
			if (!currentAudioCodecName.isEmpty()) {
				advOutFFAEncoder->setCurrentText(currentAudioCodecName);
			} else if (!defaultAudioCodecName.isEmpty()) {
				advOutFFAEncoder->setCurrentText(defaultAudioCodecName);
				aEncoderId = defaultAudioId;
			}
			if (!currentVideoCodecName.isEmpty()) {
				advOutFFVEncoder->setCurrentText(currentVideoCodecName);
			} else if (!defaultVideoCodecName.isEmpty()) {
				advOutFFVEncoder->setCurrentText(defaultVideoCodecName);
				vEncoderId = defaultVideoId;
			}
			advOutFFAEncoder->blockSignals(false);
			advOutFFVEncoder->blockSignals(false);
			validateOutputs(confirmButton);
		});

	advOutFFFormat->setCurrentIndex(0);
	for (int i = 0; i < advOutFFFormat->count(); i++) {
		const QVariant v = advOutFFFormat->itemData(i);
		if (v.isNull()) {
			continue;
		}
		const auto format = formats_.value(v.toInt());
		if (format.name.toStdString() == formatName && format.mimeType.toStdString() == mimeType) {
			advOutFFFormat->setCurrentIndex(i);
			advOutFFFormatDesc->setText(format.longName);
			break;
		}
	}

	auto advOutFFMCfg = new QLineEdit;
	advOutFFMCfg->setText(muxCustom);
	connect(advOutFFMCfg, &QLineEdit::textEdited, [this, advOutFFMCfg] { muxCustom = advOutFFMCfg->text(); });
	formLayout->addRow(fiji::view::obsText("Basic.Settings.Output.Adv.FFmpeg.MuxerSettings"),
			   advOutFFMCfg);

	auto advOutFFVBitrate = new FocusScrollSpinBox;
	advOutFFVBitrate->setSingleStep(50);
	advOutFFVBitrate->setSuffix(" Kbps");
	advOutFFVBitrate->setRange(0, 1000000000);
	advOutFFVBitrate->setValue(vBitrate);
	connect(advOutFFVBitrate, QOverload<int>::of(&QSpinBox::valueChanged), [this](int value) { vBitrate = value; });
	formLayout->addRow(fiji::view::obsText("Basic.Settings.Output.VideoBitrate"),
			   advOutFFVBitrate);

	auto advOutFFVGOPSize = new FocusScrollSpinBox;
	advOutFFVGOPSize->setRange(0, 1000000000);
	advOutFFVGOPSize->setValue(gopSize);
	connect(advOutFFVGOPSize, QOverload<int>::of(&QSpinBox::valueChanged), [this](int value) { gopSize = value; });
	formLayout->addRow(fiji::view::obsText("Basic.Settings.Output.Adv.FFmpeg.GOPSize"),
			   advOutFFVGOPSize);

	auto advOutFFUseRescale = new QCheckBox;
	auto advOutFFRescale = new QComboBox;
	advOutFFUseRescale->setText(fiji::view::obsText("Basic.Settings.Output.Adv.Rescale"));
	advOutFFUseRescale->setLayoutDirection(Qt::RightToLeft);
	advOutFFUseRescale->setChecked(rescale);
	connect(advOutFFUseRescale, &QCheckBox::toggled, [this, advOutFFUseRescale, advOutFFRescale] {
		rescale = advOutFFUseRescale->isChecked();
		advOutFFRescale->setEnabled(rescale);
	});

	QRegularExpression rx("\\d{1,5}x\\d{1,5}");
	QValidator *validator = new QRegularExpressionValidator(rx, this);
	advOutFFRescale->setEditable(true);
	advOutFFRescale->lineEdit()->setValidator(validator);
	advOutFFRescale->setEnabled(rescale);
	advOutFFRescale->addItem("1280x720");
	advOutFFRescale->addItem("1920x1080");
	advOutFFRescale->addItem("2560x1440");
	advOutFFRescale->addItem("720x1280");
	advOutFFRescale->addItem("1080x1920");
	advOutFFRescale->addItem("1440x2560");
	if (scaleWidth > 0 && scaleHeight > 0) {
		advOutFFRescale->setCurrentText(QString("%1x%2").arg(scaleWidth).arg(scaleHeight));
	}

	connect(advOutFFRescale, &QComboBox::currentTextChanged, [this, advOutFFRescale] {
		auto text = advOutFFRescale->currentText();
		auto parts = text.split("x");
		if (parts.size() != 2) {
			return;
		}
		scaleWidth = parts[0].toInt();
		scaleHeight = parts[1].toInt();
	});

	formLayout->addRow(advOutFFUseRescale, advOutFFRescale);

	auto advOutFFIgnoreCompat = new QCheckBox;
	advOutFFIgnoreCompat->setText(
		fiji::view::obsText("Basic.Settings.Output.Adv.FFmpeg.IgnoreCodecCompat"));
	advOutFFIgnoreCompat->setChecked(ignoreCompat);
	connect(advOutFFIgnoreCompat, &QCheckBox::toggled, [this, advOutFFFormat](bool checked) {
		ignoreCompat = checked;
		advOutFFFormat->currentIndexChanged(advOutFFFormat->currentIndex());
	});

	formLayout->addRow(nullptr, advOutFFIgnoreCompat);

	connect(advOutFFVEncoder, QOverload<int>::of(&QComboBox::currentIndexChanged), [this, advOutFFVEncoder] {
		auto variant = advOutFFVEncoder->currentData();
		if (variant.isNull()) {
			return;
		}
		auto codec = variant.value<std::tuple<std::string, int>>();
		vEncoder = std::get<0>(codec);
		vEncoderId = std::get<1>(codec);
	});
	formLayout->addRow(fiji::view::obsText("Basic.Settings.Output.Adv.FFmpeg.VEncoder"),
			   advOutFFVEncoder);

	auto advOutFFVCfg = new QLineEdit;
	advOutFFVCfg->setText(vEncCustom);
	connect(advOutFFVCfg, &QLineEdit::textEdited, [this, advOutFFVCfg] { vEncCustom = advOutFFVCfg->text(); });

	formLayout->addRow(fiji::view::obsText("Basic.Settings.Output.Adv.FFmpeg.VEncoderSettings"),
			   advOutFFVCfg);

	auto advOutFFABitrate = new FocusScrollSpinBox;
	advOutFFABitrate->setRange(32, 4096);
	advOutFFABitrate->setSingleStep(16);
	advOutFFABitrate->setValue(aBitrate);
	advOutFFABitrate->setSuffix(" Kbps");
	connect(advOutFFABitrate, QOverload<int>::of(&QSpinBox::valueChanged), [this](int value) { aBitrate = value; });

	formLayout->addRow(fiji::view::obsText("Basic.Settings.Output.AudioBitrate"),
			   advOutFFABitrate);

	auto trackLayout = new QHBoxLayout;
	for (int i = 0; i < 6; i++) {
		auto trackBtn = new QCheckBox(QString::number(i + 1));
		trackBtn->setChecked((aMixes & (1 << i)) != 0);
		connect(trackBtn, &QCheckBox::toggled, [this, i](bool checked) {
			if (checked) {
				aMixes |= (1 << i);
			} else {
				aMixes &= ~(1 << i);
			}
		});
		trackLayout->addWidget(trackBtn);
	}

	formLayout->addRow(fiji::view::obsText("Basic.Settings.Output.Adv.AudioTrack"), trackLayout);

	connect(advOutFFAEncoder, QOverload<int>::of(&QComboBox::currentIndexChanged), [this, advOutFFAEncoder] {
		auto variant = advOutFFAEncoder->currentData();
		if (variant.isNull()) {
			return;
		}
		auto codec = variant.value<std::tuple<std::string, int>>();
		aEncoder = std::get<0>(codec);
		aEncoderId = std::get<1>(codec);
	});
	formLayout->addRow(fiji::view::obsText("Basic.Settings.Output.Adv.FFmpeg.AEncoder"),
			   advOutFFAEncoder);

	auto advOutFFACfg = new QLineEdit;
	advOutFFACfg->setText(aEncCustom);
	connect(advOutFFACfg, &QLineEdit::textEdited, [this, advOutFFACfg] { aEncCustom = advOutFFACfg->text(); });

	formLayout->addRow(fiji::view::obsText("Basic.Settings.Output.Adv.FFmpeg.AEncoderSettings"),
			   advOutFFACfg);

	auto controlsLayout = new QHBoxLayout;
	controlsLayout->setSpacing(0);
	controlsLayout->setContentsMargins(0, 0, 0, 0);

	connect(confirmButton, &QPushButton::clicked, [this] { accept(); });
	controlsLayout->addWidget(confirmButton, 0, Qt::AlignRight);

	QScrollArea *scrollArea = new QScrollArea;
	scrollArea->setWidgetResizable(true);
	scrollArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	auto w = new QWidget;
	w->setLayout(formLayout);
	scrollArea->setWidget(w);

	pageLayout->addWidget(scrollArea);
	pageLayout->addLayout(controlsLayout);

	setLayout(pageLayout);
}

void FfmpegOutputDialog::validateOutputs(QPushButton *confirmButton)
{
	if (outputName.isEmpty() || otherNames.contains(outputName)) {
		confirmButton->setEnabled(false);
		return;
	}
	if (formatName.empty()) {
		confirmButton->setEnabled(false);
		return;
	}
	if (saveFile && (extension.empty() || path.isEmpty() || filenameFormat.isEmpty())) {
		confirmButton->setEnabled(false);
		return;
	}
	if (!saveFile && url.isEmpty()) {
		confirmButton->setEnabled(false);
		return;
	}
	confirmButton->setEnabled(true);
}

void FfmpegOutputDialog::SaveSettings(fiji::model::Data settings)
{
	// Set the info from the output dialog
	settings.setString("name", outputName.toUtf8().constData());
	settings.setBool("save_file", saveFile);
	settings.setString("directory", path.toUtf8().constData());
	settings.setString("extension", extension.c_str());
	settings.setString("format", filenameFormat.toUtf8().constData());
	//settings.setBool("overwrite_if_exists", overwriteIfExists);
	settings.setBool("allow_spaces", allowSpaces);

	settings.setString("url", url.toUtf8().constData());
	settings.setString("format_name", formatName.c_str());
	settings.setString("format_mime_type", mimeType.c_str());
	settings.setString("muxer_settings", muxCustom.toUtf8().constData());
	settings.setInt("gop_size", gopSize);
	settings.setInt("video_bitrate", vBitrate);
	settings.setBool("rescale", rescale);
	settings.setInt("scale_width", scaleWidth);
	settings.setInt("scale_height", scaleHeight);
	settings.setString("video_encoder", vEncoder.c_str());
	settings.setInt("video_encoder_id", vEncoderId);
	settings.setString("video_settings", vEncCustom.toUtf8().constData());
	settings.setInt("audio_bitrate", aBitrate);
	settings.setString("audio_encoder", aEncoder.c_str());
	settings.setInt("audio_encoder_id", aEncoderId);
	settings.setString("audio_settings", aEncCustom.toUtf8().constData());
	settings.setInt("audio_mixes", aMixes);
}
