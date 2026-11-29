/******************************************************************************
    Copyright (C) 2014-2015 by Ruwen Hahn <palana@stunned.de>

    This program is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation, either version 2 of the License, or
    (at your option) any later version.

    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with this program.  If not, see <http://www.gnu.org/licenses/>.
******************************************************************************/

#include "hotkey-edit.hpp"

#include <QPointer>
#include <QStyle>
#include <QAction>

#include "../text.hpp"

namespace {
fiji::model::HotkeyPort *port = nullptr;
} // namespace

void fiji::view::setHotkeyPort(model::HotkeyPort *p)
{
	port = p;
}

fiji::model::HotkeyPort *fiji::view::hotkeyPort()
{
	return port;
}

void OBSHotkeyEdit::keyPressEvent(QKeyEvent *event)
{
	if (event->isAutoRepeat() || !port) {
		return;
	}
	HandleNewKey(port->fromKey(event->key(), event->nativeVirtualKey(), event->modifiers(), false));
}

QVariant OBSHotkeyEdit::inputMethodQuery(Qt::InputMethodQuery query) const
{
	if (query == Qt::ImEnabled) {
		return false;
	} else {
		return QLineEdit::inputMethodQuery(query);
	}
}

#ifdef __APPLE__
void OBSHotkeyEdit::keyReleaseEvent(QKeyEvent *event)
{
	if (event->isAutoRepeat() || !port) {
		return;
	}
	HandleNewKey(port->fromKey(event->key(), event->nativeVirtualKey(), event->modifiers(), true));
}
#endif

void OBSHotkeyEdit::mousePressEvent(QMouseEvent *event)
{
	if (port) {
		HandleNewKey(port->fromMouse(event->button(), event->modifiers()));
	}
}

void OBSHotkeyEdit::HandleNewKey(fiji::model::KeyCombo new_key)
{
	if (new_key == key || (new_key).isEmpty())
		return;

	key = new_key;

	changed = true;
	emit KeyChanged(key);

	RenderKey();
}

void OBSHotkeyEdit::RenderKey()
{
	setText(port ? port->text(key) : QString());
}

void OBSHotkeyEdit::ResetKey()
{
	key = original;

	changed = false;
	emit KeyChanged(key);

	RenderKey();
}

void OBSHotkeyEdit::ClearKey()
{
	key = fiji::model::KeyCombo{};

	changed = true;
	emit KeyChanged(key);

	RenderKey();
}

void OBSHotkeyEdit::UpdateDuplicationState()
{
	if (dupeIcon && dupeIcon->isVisible() != hasDuplicate) {
		dupeIcon->setVisible(hasDuplicate);
		update();
	}
}

void OBSHotkeyEdit::InitSignalHandler()
{
	if (port) {
		connect(port, &fiji::model::HotkeyPort::layoutChanged, this, &OBSHotkeyEdit::ReloadKeyLayout);
	}
}

void OBSHotkeyEdit::CreateDupeIcon()
{
	dupeIcon = addAction(QIcon::fromTheme("obs", QIcon(":/res/images/warning.svg")), ActionPosition::TrailingPosition);
	dupeIcon->setToolTip(fiji::view::obsText("Basic.Settings.Hotkeys.DuplicateWarning"));
	QObject::connect(dupeIcon, &QAction::triggered, [=] { emit SearchKey(key); });
	dupeIcon->setVisible(false);
}

void OBSHotkeyEdit::ReloadKeyLayout()
{
	RenderKey();
}

void OBSHotkeyWidget::SetKeyCombinations(const std::vector<fiji::model::KeyCombo> &combos)
{
	if (combos.empty())
		AddEdit(fiji::model::KeyCombo{});

	for (auto combo : combos)
		AddEdit(combo);
}

bool OBSHotkeyWidget::Changed() const
{
	return changed || std::any_of(begin(edits), end(edits), [](OBSHotkeyEdit *edit) { return edit->changed; });
}

void OBSHotkeyWidget::Apply()
{
	for (auto &edit : edits) {
		edit->original = edit->key;
		edit->changed = false;
	}

	changed = false;

	for (auto &revertButton : revertButtons)
		revertButton->setEnabled(false);
}

void OBSHotkeyWidget::GetCombinations(std::vector<fiji::model::KeyCombo> &combinations) const
{
	combinations.clear();
	for (auto &edit : edits)
		if (!(edit->key).isEmpty())
			combinations.emplace_back(edit->key);
}

void OBSHotkeyWidget::Save()
{
	std::vector<fiji::model::KeyCombo> combinations;
	Save(combinations);
}

void OBSHotkeyWidget::Save(std::vector<fiji::model::KeyCombo> &combinations)
{
	GetCombinations(combinations);
	Apply();

	ignoreChangedBindings = true;
	if (port) {
		port->setBindings(id, QList<fiji::model::KeyCombo>(combinations.begin(), combinations.end()));
	}
	ignoreChangedBindings = false;
}

void OBSHotkeyWidget::AddEdit(fiji::model::KeyCombo combo, int idx)
{
	auto edit = new OBSHotkeyEdit(parentWidget(), combo);
	edit->setToolTip(toolTip);

	auto revert = new QPushButton;
	revert->setProperty("themeID", "revertIcon");
	revert->setProperty("class", "icon-revert");
	revert->setToolTip(fiji::view::obsText("Revert"));
	revert->setEnabled(false);

	auto clear = new QPushButton;
	clear->setProperty("themeID", "clearIconSmall");
	clear->setProperty("class", "icon-trash");
	clear->setToolTip(fiji::view::obsText("Clear"));
	clear->setEnabled(!(combo).isEmpty());

	QObject::connect(edit, &OBSHotkeyEdit::KeyChanged, [=](fiji::model::KeyCombo new_combo) {
		clear->setEnabled(!(new_combo).isEmpty());
		revert->setEnabled(edit->original != new_combo);
	});

	auto add = new QPushButton;
	add->setProperty("themeID", "addIconSmall");
	add->setProperty("class", "icon-plus");
	add->setToolTip(fiji::view::obsText("Add"));

	auto remove = new QPushButton;
	remove->setProperty("themeID", "removeIconSmall");
	remove->setProperty("class", "icon-minus");
	remove->setToolTip(fiji::view::obsText("Remove"));
	remove->setEnabled(removeButtons.size() > 0);

	auto CurrentIndex = [&, remove] {
		auto res = std::find(begin(removeButtons), end(removeButtons), remove);
		return std::distance(begin(removeButtons), res);
	};

	QObject::connect(add, &QPushButton::clicked, [&, CurrentIndex] { AddEdit(fiji::model::KeyCombo{}, (int)CurrentIndex() + 1); });

	QObject::connect(remove, &QPushButton::clicked, [&, CurrentIndex] { RemoveEdit(CurrentIndex()); });

	QHBoxLayout *subLayout = new QHBoxLayout;
	subLayout->setContentsMargins(0, 4, 0, 0);
	subLayout->addWidget(edit);
	subLayout->addWidget(revert);
	subLayout->addWidget(clear);
	subLayout->addWidget(add);
	subLayout->addWidget(remove);

	if (removeButtons.size() == 1)
		removeButtons.front()->setEnabled(true);

	if (idx != -1) {
		revertButtons.insert(begin(revertButtons) + idx, revert);
		removeButtons.insert(begin(removeButtons) + idx, remove);
		edits.insert(begin(edits) + idx, edit);
	} else {
		revertButtons.emplace_back(revert);
		removeButtons.emplace_back(remove);
		edits.emplace_back(edit);
	}

	layout()->insertLayout(idx, subLayout);

	QObject::connect(revert, &QPushButton::clicked, edit, &OBSHotkeyEdit::ResetKey);
	QObject::connect(clear, &QPushButton::clicked, edit, &OBSHotkeyEdit::ClearKey);

	QObject::connect(edit, &OBSHotkeyEdit::KeyChanged, [&](fiji::model::KeyCombo) { emit KeyChanged(); });
	QObject::connect(edit, &OBSHotkeyEdit::SearchKey, [=](fiji::model::KeyCombo c) { emit SearchKey(c); });
}

void OBSHotkeyWidget::RemoveEdit(size_t idx, bool signal)
{
	auto &edit = *(begin(edits) + idx);
	if (!(edit->original).isEmpty() && signal) {
		changed = true;
	}

	revertButtons.erase(begin(revertButtons) + idx);
	removeButtons.erase(begin(removeButtons) + idx);
	edits.erase(begin(edits) + idx);

	auto item = layout()->takeAt(static_cast<int>(idx));
	QLayoutItem *child = nullptr;
	while ((child = item->layout()->takeAt(0))) {
		delete child->widget();
		delete child;
	}
	delete item;

	if (removeButtons.size() == 1)
		removeButtons.front()->setEnabled(false);

	emit KeyChanged();
}

void OBSHotkeyWidget::HandleChangedBindings(size_t id_)
{
	if (ignoreChangedBindings || id != id_)
		return;

	std::vector<fiji::model::KeyCombo> bindings;
	if (port) {
		for (const auto &c : port->bindings(id)) {
			bindings.push_back(c);
		}
	}

	while (edits.size() > 0)
		RemoveEdit(edits.size() - 1, false);

	SetKeyCombinations(bindings);
}

static inline void updateStyle(QWidget *widget)
{
	auto style = widget->style();
	style->unpolish(widget);
	style->polish(widget);
	widget->update();
}

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
void OBSHotkeyWidget::enterEvent(QEnterEvent *event)
#else
void OBSHotkeyWidget::enterEvent(QEvent *event)
#endif
{
	if (!label)
		return;

	event->accept();
	label->highlightPair(true);
}

void OBSHotkeyWidget::leaveEvent(QEvent *event)
{
	if (!label)
		return;

	event->accept();
	label->highlightPair(false);
}

void OBSHotkeyLabel::highlightPair(bool highlight)
{
	if (!pairPartner)
		return;

	pairPartner->setProperty("hotkeyPairHover", highlight);
	updateStyle(pairPartner);
	setProperty("hotkeyPairHover", highlight);
	updateStyle(this);
}

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
void OBSHotkeyLabel::enterEvent(QEnterEvent *event)
#else
void OBSHotkeyLabel::enterEvent(QEvent *event)
#endif
{

	if (!pairPartner)
		return;

	event->accept();
	highlightPair(true);
}

void OBSHotkeyLabel::leaveEvent(QEvent *event)
{
	if (!pairPartner)
		return;

	event->accept();
	highlightPair(false);
}

void OBSHotkeyLabel::setToolTip(const QString &toolTip)
{
	QLabel::setToolTip(toolTip);
	if (widget)
		widget->setToolTip(toolTip);
}
