#include "data.hpp"

#include <QHash>
#include <QList>

namespace fiji::model {

// A value is a plain QVariant, or a Data / DataArray (held by their nodes, so they stay shared).
struct Data::Node {
	QHash<QString, QVariant> values;
	QHash<QString, QVariant> defaults;
	QStringList order; // keys in the order they were first set, as obs_data keeps them
	void touch(const QString &key)
	{
		if (!order.contains(key)) {
			order.append(key);
		}
	}
};

struct DataArray::Node {
	QList<Data> items;
};

}
Q_DECLARE_METATYPE(fiji::model::Data)
Q_DECLARE_METATYPE(fiji::model::DataArray)
namespace fiji::model {

Data::Data() : node_(std::make_shared<Node>()) {}

Data Data::null()
{
	return Data(std::shared_ptr<Node>());
}

QVariant Data::value(const QString &key) const
{
	if (!node_) {
		return {};
	}
	auto it = node_->values.constFind(key);
	if (it != node_->values.constEnd()) {
		return *it;
	}
	return node_->defaults.value(key);
}

QString Data::getString(const QString &key) const
{
	const QVariant v = value(key);
	return v.typeId() == QMetaType::QString ? v.toString() : QString();
}

long long Data::getInt(const QString &key) const
{
	const QVariant v = value(key);
	if (v.typeId() == QMetaType::Double) {
		return (long long)v.toDouble();
	}
	return v.canConvert<long long>() && v.typeId() != QMetaType::QString ? v.toLongLong() : 0;
}

double Data::getDouble(const QString &key) const
{
	const QVariant v = value(key);
	return v.canConvert<double>() && v.typeId() != QMetaType::QString ? v.toDouble() : 0.0;
}

bool Data::getBool(const QString &key) const
{
	const QVariant v = value(key);
	return v.typeId() == QMetaType::Bool ? v.toBool() : false;
}

Data Data::getObj(const QString &key) const
{
	const QVariant v = value(key);
	return v.canConvert<Data>() && v.userType() == qMetaTypeId<Data>() ? v.value<Data>() : Data::null();
}

DataArray Data::getArray(const QString &key) const
{
	const QVariant v = value(key);
	return v.userType() == qMetaTypeId<DataArray>() ? v.value<DataArray>() : DataArray::null();
}

void Data::setString(const QString &key, const QString &v) const
{
	node_->values.insert(key, v);
	node_->touch(key);
}

void Data::setInt(const QString &key, long long v) const
{
	node_->values.insert(key, QVariant::fromValue(v));
	node_->touch(key);
}

void Data::setDouble(const QString &key, double v) const
{
	node_->values.insert(key, v);
	node_->touch(key);
}

void Data::setBool(const QString &key, bool v) const
{
	node_->values.insert(key, v);
	node_->touch(key);
}

void Data::setObj(const QString &key, const Data &v) const
{
	if (v.isNull()) {
		erase(key);
		return;
	}
	node_->values.insert(key, QVariant::fromValue(v));
	node_->touch(key);
}

void Data::setArray(const QString &key, const DataArray &v) const
{
	if (v.isNull()) {
		erase(key);
		return;
	}
	node_->values.insert(key, QVariant::fromValue(v));
	node_->touch(key);
}

void Data::setDefaultString(const QString &key, const QString &v) const
{
	node_->defaults.insert(key, v);
}

void Data::setDefaultInt(const QString &key, long long v) const
{
	node_->defaults.insert(key, QVariant::fromValue(v));
}

void Data::setDefaultDouble(const QString &key, double v) const
{
	node_->defaults.insert(key, v);
}

void Data::setDefaultBool(const QString &key, bool v) const
{
	node_->defaults.insert(key, v);
}

bool Data::hasUserValue(const QString &key) const
{
	return node_ && node_->values.contains(key);
}

void Data::erase(const QString &key) const
{
	if (node_) {
		node_->values.remove(key);
		node_->order.removeAll(key);
	}
}

namespace {
QVariant deepCopy(const QVariant &v)
{
	if (v.userType() == qMetaTypeId<Data>()) {
		return QVariant::fromValue(v.value<Data>().copy());
	}
	if (v.userType() == qMetaTypeId<DataArray>()) {
		return QVariant::fromValue(DataArray::fromJson(v.value<DataArray>().toJson()));
	}
	return v;
}
} // namespace

void Data::apply(const Data &other) const
{
	if (!node_ || !other.node_) {
		return;
	}
	for (const auto &key : other.node_->order) {
		node_->values.insert(key, deepCopy(other.node_->values.value(key)));
		node_->touch(key);
	}
}

Data Data::copy() const
{
	if (!node_) {
		return null();
	}
	Data out;
	out.node_->defaults = node_->defaults;
	out.apply(*this);
	return out;
}

QJsonObject Data::toJson() const
{
	QJsonObject json;
	if (!node_) {
		return json;
	}
	for (const auto &key : node_->order) {
		const QVariant v = node_->values.value(key);
		if (v.userType() == qMetaTypeId<Data>()) {
			json.insert(key, v.value<Data>().toJson());
		} else if (v.userType() == qMetaTypeId<DataArray>()) {
			json.insert(key, v.value<DataArray>().toJson());
		} else {
			json.insert(key, QJsonValue::fromVariant(v));
		}
	}
	return json;
}

Data Data::fromJson(const QJsonObject &json)
{
	Data d;
	for (auto it = json.constBegin(); it != json.constEnd(); ++it) {
		const QJsonValue v = it.value();
		if (v.isObject()) {
			d.setObj(it.key(), fromJson(v.toObject()));
		} else if (v.isArray()) {
			d.setArray(it.key(), DataArray::fromJson(v.toArray()));
		} else if (v.isBool()) {
			d.setBool(it.key(), v.toBool());
		} else if (v.isString()) {
			d.setString(it.key(), v.toString());
		} else if (v.isDouble()) {
			const double x = v.toDouble();
			if (x == double((long long)x) && qAbs(x) < 9.0e15) {
				d.setInt(it.key(), (long long)x);
			} else {
				d.setDouble(it.key(), x);
			}
		}
	}
	return d;
}

DataArray::DataArray() : node_(std::make_shared<Node>()) {}

DataArray DataArray::null()
{
	return DataArray(std::shared_ptr<Node>());
}

int DataArray::count() const
{
	return node_ ? int(node_->items.size()) : 0;
}

Data DataArray::item(int index) const
{
	return node_ && index >= 0 && index < node_->items.size() ? node_->items.at(index) : Data::null();
}

void DataArray::append(const Data &item) const
{
	node_->items.append(item);
}

void DataArray::insert(int index, const Data &item) const
{
	node_->items.insert(qBound(0, index, int(node_->items.size())), item);
}

void DataArray::erase(int index) const
{
	if (node_ && index >= 0 && index < node_->items.size()) {
		node_->items.removeAt(index);
	}
}

QJsonArray DataArray::toJson() const
{
	QJsonArray json;
	for (int i = 0; i < count(); i++) {
		json.append(item(i).toJson());
	}
	return json;
}

DataArray DataArray::fromJson(const QJsonArray &json)
{
	DataArray a;
	for (const auto &v : json) {
		a.append(v.isObject() ? Data::fromJson(v.toObject()) : Data());
	}
	return a;
}

} // namespace fiji::model
