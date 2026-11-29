#pragma once

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QMainWindow>
#include <QTextEdit>
#include <QGroupBox>
#include <QListWidget>
#include <QSpinBox>
#include <QFormLayout>
#include <QRadioButton>
#include <QLabel>
#include <QIcon>
#include <QString>
#include <QToolButton>
#include "widgets/hotkey-edit.hpp"
#include "../controller/settings-controller.hpp"
#include "../model/data.hpp"

#include <map>
#include <vector>

// VIEW layer: the plugin's settings dialog (General, Canvas, Output, Help). It edits a copy of the profile as
// model::Data; the app writes it back when the dialog is accepted. Everything it needs from OBS comes through the
// settings controller. It keeps OBS's class name so OBS's themes give it OBS's settings icons.

class OBSBasicSettings : public QDialog {
	Q_OBJECT
	Q_PROPERTY(QIcon generalIcon READ GetGeneralIcon WRITE SetGeneralIcon DESIGNABLE true)
	Q_PROPERTY(QIcon appearanceIcon READ GetAppearanceIcon WRITE SetAppearanceIcon DESIGNABLE true)
	Q_PROPERTY(QIcon streamIcon READ GetStreamIcon WRITE SetStreamIcon DESIGNABLE true)
	Q_PROPERTY(QIcon outputIcon READ GetOutputIcon WRITE SetOutputIcon DESIGNABLE true)
	Q_PROPERTY(QIcon audioIcon READ GetAudioIcon WRITE SetAudioIcon DESIGNABLE true)
	Q_PROPERTY(QIcon videoIcon READ GetVideoIcon WRITE SetVideoIcon DESIGNABLE true)
	Q_PROPERTY(QIcon hotkeysIcon READ GetHotkeysIcon WRITE SetHotkeysIcon DESIGNABLE true)
	Q_PROPERTY(QIcon accessibilityIcon READ GetAccessibilityIcon WRITE SetAccessibilityIcon DESIGNABLE true)
	Q_PROPERTY(QIcon advancedIcon READ GetAdvancedIcon WRITE SetAdvancedIcon DESIGNABLE true)
	Q_PROPERTY(QIcon helpIcon READ GetHelpIcon WRITE SetHelpIcon DESIGNABLE true)
	Q_PROPERTY(QIcon canvasIcon READ GetCanvasIcon WRITE SetCanvasIcon DESIGNABLE true)
private:
	QListWidget *listWidget;

	QIcon GetGeneralIcon() const;
	QIcon GetAppearanceIcon() const;
	QIcon GetStreamIcon() const;
	QIcon GetOutputIcon() const;
	QIcon GetAudioIcon() const;
	QIcon GetVideoIcon() const;
	QIcon GetHotkeysIcon() const;
	QIcon GetAccessibilityIcon() const;
	QIcon GetAdvancedIcon() const;
	QIcon GetHelpIcon() const;
	QIcon GetCanvasIcon() const;

	void AddCanvas(QFormLayout *canvasLayout, fiji::model::Data settings, fiji::model::DataArray canvas);
	void AddUnmanagedCanvas(const std::string name);
	void AddOutput(QFormLayout *outputsLayout, fiji::model::Data settings, fiji::model::DataArray outputs, bool isNew = false);
	void AddVideoEncoderPage(QTabWidget *tabWidget, fiji::model::Data output_settings, fiji::model::DataArray outputs,
				 QComboBox *canvasCombo, int idx);
	void AddCanvas();

	void LoadOutputLayout(fiji::model::Data settings, QFormLayout *outputLayout, fiji::model::DataArray outputs,
			      QToolButton *streaming_title, bool isNew);
	bool UpdateVideoEncoderIndexCombo(QComboBox *videoEncoderIndex, fiji::model::Data settings, fiji::model::DataArray outputs);

	fiji::model::Data main_settings = fiji::model::Data::null();
	fiji::model::DataArray extra_outputs = fiji::model::DataArray::null();

	fiji::controller::SettingsController &settings_;
	std::map<QWidget *, fiji::controller::EncoderFormController *> video_encoder_forms;
	std::map<QWidget *, fiji::controller::EncoderFormController *> audio_encoder_forms;
	void AddEncoderForm(std::map<QWidget *, fiji::controller::EncoderFormController *> &forms, QWidget *key,
			    const QString &encoder, fiji::model::Data encoderSettings, QFormLayout *layout);

	std::vector<std::pair<QComboBox *, QString>> sourceCombos;

	QFormLayout *canvasLayout;
	QFormLayout *outputsLayout;

	QTextEdit *troubleshooterText;

	QToolButton *generalCanvasButton;
	QToolButton *generalOutputsButton;
	QToolButton *generalHelpButton;

	QCheckBox *mainStream;
	QCheckBox *mainRecord;
	QCheckBox *mainBacktrack;
	QCheckBox *mainVirtualCam;

	std::vector<OBSHotkeyWidget *> hotkeys;

	void AddStream();
	void AddRecord(bool backtrack);
	void AddVirtualCam();
	void AddFfmpeg();
	void LoadSourceCombos();

	size_t GetHotkeyByName(const char *name);
	std::vector<fiji::model::KeyCombo> GetCombosForHotkey(size_t hotkey);

private slots:
	void SetGeneralIcon(const QIcon &icon);
	void SetAppearanceIcon(const QIcon &icon);
	void SetStreamIcon(const QIcon &icon);
	void SetOutputIcon(const QIcon &icon);
	void SetAudioIcon(const QIcon &icon);
	void SetVideoIcon(const QIcon &icon);
	void SetHotkeysIcon(const QIcon &icon);
	void SetAccessibilityIcon(const QIcon &icon);
	void SetAdvancedIcon(const QIcon &icon);
	void SetHelpIcon(const QIcon &icon);
	void SetCanvasIcon(const QIcon &icon);

public:
	explicit OBSBasicSettings(fiji::controller::SettingsController &settings, QMainWindow *parent = nullptr);
	~OBSBasicSettings();

	void LoadSettings(fiji::model::Data settings);
	void ShowTab(int i);
	void SetCreateType(const char *create_type);
	void SaveHotkeys();
public slots:
};
