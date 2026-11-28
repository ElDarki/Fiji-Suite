#pragma once
#include "../model/data.hpp"
#include "../model/encoding.hpp"

#include <QDialog>
#include <QList>
#include <string>

class QPushButton;

namespace fiji::controller {
class SettingsController;
}

class FfmpegOutputDialog : public QDialog {
	Q_OBJECT
private:
	fiji::controller::SettingsController &catalog_;
	QList<fiji::model::FfmpegFormat> formats_;
	QStringList otherNames;
	QString outputName;
	bool saveFile;
	QString path;
	std::string extension;
	QString filenameFormat;
	//bool overwriteIfExists;
	bool allowSpaces;
	QString url;
	std::string formatName;
	std::string mimeType;
	QString muxCustom;
	int gopSize = 250;
	int vBitrate = 2500;
	bool rescale = false;
	int scaleWidth = 0;
	int scaleHeight = 0;
	bool ignoreCompat = false;
	std::string vEncoder;
	int vEncoderId = 0;
	QString vEncCustom;
	int aBitrate = 128;
	std::string aEncoder;
	int aEncoderId = 0;
	QString aEncCustom;
	unsigned int aMixes = 1;

	void validateOutputs(QPushButton *confirmButton);

public:
	FfmpegOutputDialog(QDialog *parent, fiji::controller::SettingsController &catalog, QStringList otherNames,
			   fiji::model::Data settings = fiji::model::Data::null());

	void SaveSettings(fiji::model::Data settings);
};
