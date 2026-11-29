#pragma once

// Data and DataArray are handles, as obs_data_t * is: copying one copies the handle, and the setters are const
// because they change the shared node, not the handle.
//
// MODEL layer: a settings tree with OBS data's semantics (obs_data_t), for editors that work without OBS: objects
// and arrays are shared (changing an item changes it wherever it is held), every getter has a default (an unset
// value reads as its default, or as zero / empty), and it converts to and from JSON as OBS writes it. The OBS layer
// turns obs_data into Data and back (obs/obs-data-bridge.hpp). Qt Core only.

#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <QVariant>
#include <memory>

namespace fiji::model {

class DataArray;

class Data {
public:
	Data();                       // a new, empty object
	static Data null();           // no object (as a missing obs_data_get_obj)
	bool isNull() const { return !node_; }
	explicit operator bool() const { return bool(node_); }
	bool operator==(const Data &other) const { return node_ == other.node_; }

	QString getString(const QString &key) const;
	long long getInt(const QString &key) const;
	double getDouble(const QString &key) const;
	bool getBool(const QString &key) const;
	Data getObj(const QString &key) const;      // null when not an object
	DataArray getArray(const QString &key) const; // null when not an array

	void setString(const QString &key, const QString &value) const;
	void setInt(const QString &key, long long value) const;
	void setDouble(const QString &key, double value) const;
	void setBool(const QString &key, bool value) const;
	void setObj(const QString &key, const Data &value) const;
	void setArray(const QString &key, const DataArray &value) const;

	void setDefaultString(const QString &key, const QString &value) const;
	void setDefaultInt(const QString &key, long long value) const;
	void setDefaultDouble(const QString &key, double value) const;
	void setDefaultBool(const QString &key, bool value) const;

	bool hasUserValue(const QString &key) const;
	void erase(const QString &key) const;
	void apply(const Data &other) const; // other's values over these (deep copies of its objects and arrays)
	Data copy() const;             // a deep copy

	QJsonObject toJson() const;    // the values set (defaults are not written, as OBS saves)
	static Data fromJson(const QJsonObject &json);

private:
	struct Node;
	explicit Data(std::shared_ptr<Node> node) : node_(std::move(node)) {}
	QVariant value(const QString &key) const;
	friend class DataArray;
	std::shared_ptr<Node> node_;
};

class DataArray {
public:
	DataArray();                 // a new, empty array
	static DataArray null();
	bool isNull() const { return !node_; }
	explicit operator bool() const { return bool(node_); }

	int count() const;
	Data item(int index) const;  // null when out of range
	void append(const Data &item) const;
	void insert(int index, const Data &item) const;
	void erase(int index) const;
	template<typename F> void forEach(F f) const
	{
		for (int i = 0; i < count(); i++) {
			f(item(i));
		}
	}

	QJsonArray toJson() const;
	static DataArray fromJson(const QJsonArray &json);

private:
	struct Node;
	explicit DataArray(std::shared_ptr<Node> node) : node_(std::move(node)) {}
	friend class Data;
	std::shared_ptr<Node> node_;
};

} // namespace fiji::model
