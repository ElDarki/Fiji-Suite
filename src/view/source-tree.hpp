#pragma once

// VIEW layer: the list of a scene's sources (OBS's source list): rows with visibility and lock toggles, groups that
// open and close, renaming in place, drag and drop. It knows the scene's items only as model::SceneItem handles and
// asks a model::SceneItemsPort for everything else.

#include "../model/scene-items.hpp"

#include <QAbstractListModel>
#include <QCheckBox>
#include <QFrame>
#include <QListView>
#include <QPointer>
#include <QStaticText>
#include <QStyledItemDelegate>
#include <QVector>

class QLabel;
class QLineEdit;
class QSpacerItem;
class QHBoxLayout;
class LockedCheckBox;
class VisibilityCheckBox;
class SourceTree;

class SourceTreeSubItemCheckBox : public QCheckBox {
	Q_OBJECT
};

class SourceTreeItem : public QFrame {
	Q_OBJECT
	friend class SourceTree;
	friend class SourceTreeModel;

	void mouseDoubleClickEvent(QMouseEvent *event) override;
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
	void enterEvent(QEnterEvent *event) override;
#else
	void enterEvent(QEvent *event) override;
#endif
	void leaveEvent(QEvent *event) override;
	bool eventFilter(QObject *object, QEvent *event) override;
	void Update(bool force);

	enum class Type {
		Unknown,
		Item,
		Group,
		SubItem,
	};

	Type type = Type::Unknown;

public:
	explicit SourceTreeItem(SourceTree *tree, fiji::model::SceneItem sceneitem);
	~SourceTreeItem() override;
	bool IsEditing();

private:
	QSpacerItem *spacer = nullptr;
	QCheckBox *expand = nullptr;
	QLabel *iconLabel = nullptr;
	VisibilityCheckBox *vis = nullptr;
	LockedCheckBox *lock = nullptr;
	QHBoxLayout *boxLayout = nullptr;
	QLabel *label = nullptr;
	QLineEdit *editor = nullptr;
	SourceTree *tree;
	fiji::model::SceneItem sceneitem;

	void paintEvent(QPaintEvent *event) override;
	void ExitEditModeInternal(bool save);

private slots:
	void Clear();
	void EnterEditMode();
	void ExitEditMode(bool save);
	void VisibilityChanged(bool visible);
	void LockedChanged(bool locked);
	void Renamed(const QString &name);
	void ExpandClicked(bool checked);
	void Select();
	void Deselect();
};

class SourceTreeModel : public QAbstractListModel {
	Q_OBJECT
	friend class SourceTree;
	friend class SourceTreeItem;

	SourceTree *st;
	QVector<fiji::model::SceneItem> items;
	bool hasGroups = false;

	void Clear();
	void SceneChanged();
	void ReorderItems();
	void Add(fiji::model::SceneItem item);
	void Remove(fiji::model::SceneItem item);
	fiji::model::SceneItem Get(int idx);
	QString GetNewGroupName();
	void AddGroup();
	void GroupSelectedItems(QModelIndexList &indices);
	void UngroupSelectedGroups(QModelIndexList &indices);
	void ExpandGroup(fiji::model::SceneItem item);
	void CollapseGroup(fiji::model::SceneItem item);
	void UpdateGroupState(bool update);

public:
	explicit SourceTreeModel(SourceTree *st);

	int rowCount(const QModelIndex &parent) const override;
	QVariant data(const QModelIndex &index, int role) const override;
	Qt::ItemFlags flags(const QModelIndex &index) const override;
	Qt::DropActions supportedDropActions() const override;
};

class SourceTree : public QListView {
	Q_OBJECT

	bool ignoreReorder = false;
	QPointer<fiji::model::SceneItemsPort> port; // its owner may go first when a dock closes

	friend class SourceTreeModel;
	friend class SourceTreeItem;

	bool textPrepared = false;
	QStaticText textNoSources;
	bool iconsVisible = true;

	void UpdateNoSourcesMessage();
	void ResetWidgets();
	void UpdateWidget(const QModelIndex &idx, fiji::model::SceneItem item);
	void UpdateWidgets(bool force = false);

public:
	inline SourceTreeModel *GetStm() const { return reinterpret_cast<SourceTreeModel *>(model()); }
	inline SourceTreeItem *GetItemWidget(int idx)
	{
		QWidget *widget = indexWidget(GetStm()->createIndex(idx, 0));
		return reinterpret_cast<SourceTreeItem *>(widget);
	}

	// `port` answers for the shown scene; the tree does not own it.
	explicit SourceTree(fiji::model::SceneItemsPort *port, QWidget *parent = nullptr);

	fiji::model::SceneItemsPort *Port() const { return port.data(); }
	inline bool IgnoreReorder() const { return ignoreReorder; }
	inline void Clear() { GetStm()->Clear(); }
	inline void Add(fiji::model::SceneItem item) { GetStm()->Add(item); }
	inline fiji::model::SceneItem Get(int idx) { return GetStm()->Get(idx); }
	inline QString GetNewGroupName() { return GetStm()->GetNewGroupName(); }
	void SelectItem(fiji::model::SceneItem sceneitem, bool select);
	bool MultipleBaseSelected() const;
	bool GroupsSelected() const;
	bool GroupedItemsSelected() const;
	void UpdateIcons();
	void SetIconsVisible(bool visible);

public slots:
	inline void ReorderItems() { GetStm()->ReorderItems(); }
	inline void RefreshItems() { GetStm()->SceneChanged(); }
	void Remove(fiji::model::SceneItem item);
	void GroupSelectedItems();
	void UngroupSelectedGroups();
	void AddGroup();
	bool Edit(int idx);
	void NewGroupEdit(int idx);

protected:
	void mouseDoubleClickEvent(QMouseEvent *event) override;
	void dropEvent(QDropEvent *event) override;
	void paintEvent(QPaintEvent *event) override;
	void selectionChanged(const QItemSelection &selected, const QItemSelection &deselected) override;
};

class SourceTreeDelegate : public QStyledItemDelegate {
	Q_OBJECT

public:
	SourceTreeDelegate(QObject *parent);
	QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override;
};
