/*
 * Cantata
 *
 * Copyright (c) 2011-2022 Craig Drummond <craig.p.drummond@gmail.com>
 *
 * ----
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; see the file COPYING.  If not, write to
 * the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
 * Boston, MA 02110-1301, USA.
 */

#include "mpdbrowsepage.h"
#include "customactions.h"
#include "models/mpdlibrarymodel.h"
#include "mpd-interface/mpdconnection.h"
#include "settings.h"
#include "stdactions.h"
#include "support/action.h"
#include "support/messagebox.h"
#include "support/utils.h"
#include "widgets/icons.h"
#include "widgets/menubutton.h"
#include <QAbstractItemView>
#include <QActionGroup>
#include <QApplication>
#include <QContextMenuEvent>
#include "mpd-interface/serverfolder.h"
#include <QDir>
#include <QFileDialog>
#include <QPainter>
#include <QScrollBar>
#include <QToolTip>
#include <QDesktopServices>
#include <QMenu>
#include <QUrl>

namespace {
class FolderMenu : public QMenu {
public:
	FolderMenu(QWidget* parent, QAction* update, bool shift)
		: QMenu(parent), action(new QAction(this)), hint(MpdBrowsePage::tr("Shift: Rescan"))
	{
		action->setToolTip(update->toolTip());
		// Shift may be released before exec() returns.
		connect(action, &QAction::triggered, this, [this]() { requestedRescan = force; });
		for (auto* entry : parent->actions()) {
			addAction(entry == update ? action : entry);
		}
		setShift(shift);
	}

	QAction* scanAction() const { return action; }
	bool rescan() const { return requestedRescan; }

protected:
	void keyPressEvent(QKeyEvent* event) override
	{
		if (event->key() == Qt::Key_Shift) {
			setShift(true);
		}
		else {
			QMenu::keyPressEvent(event);
		}
	}

	void keyReleaseEvent(QKeyEvent* event) override
	{
		if (event->key() == Qt::Key_Shift) {
			setShift(false);
		}
		else {
			QMenu::keyReleaseEvent(event);
		}
	}

	void paintEvent(QPaintEvent* event) override
	{
		QMenu::paintEvent(event);
		if (!force && action->isEnabled()) {
			QPainter painter(this);
			painter.setPen(palette().color(activeAction() == action ? QPalette::HighlightedText : QPalette::Text));
			painter.setOpacity(0.65);
			painter.drawText(actionGeometry(action).adjusted(12, 0, -12, 0), Qt::AlignTrailing | Qt::AlignVCenter, hint);
		}
	}

	bool event(QEvent* event) override
	{
		if (event->type() == QEvent::ToolTip) {
			auto* help = static_cast<QHelpEvent*>(event);
			if (actionAt(help->pos()) == action) {
				QToolTip::showText(help->globalPos(), action->toolTip(), this, actionGeometry(action));
				return true;
			}
		}
		return QMenu::event(event);
	}

private:
	void setShift(bool shift)
	{
		force = shift;
		// Reserve space for the hint without assigning a keyboard shortcut.
		const int width = fontMetrics().horizontalAdvance(hint);
		const int space = qMax(1, fontMetrics().horizontalAdvance(' '));
		action->setText(force ? MpdBrowsePage::tr("Force Rescan This Folder")
		                      : MpdBrowsePage::tr("Update This Folder") + '\t' + QString(width / space + 2, QChar(0xa0)));
		update();
	}

	QAction* action;
	QString hint;
	bool force = false;
	bool requestedRescan = false;
};
}

MpdBrowsePage::MpdBrowsePage(QWidget* p)
	: SinglePageWidget(p), model(this)
{
	browseAction = new Action(Icon::fa(fa::fa_solid, fa::fa_folder_open), tr("Open In File Manager"), this);
	updateFolderAction = new Action(tr("Update This Folder"), this);
	updateFolderAction->setToolTip(tr("Update this folder and its subfolders. Hold Shift to rescan all files, including unchanged ones."));
	updateFolderAction->setEnabled(false);
	connect(updateFolderAction, &QAction::triggered, this, [this]() {
		scanSelection(QApplication::keyboardModifiers().testFlag(Qt::ShiftModifier));
	});
	connect(this, &MpdBrowsePage::scanFolder, MPDConnection::self(), &MPDConnection::scanFolder, Qt::QueuedConnection);
	connect(view, SIGNAL(itemsSelected(bool)), this, SLOT(controlActions()));
	connect(view, SIGNAL(doubleClicked(const QModelIndex&)), this, SLOT(itemDoubleClicked(const QModelIndex&)));
	connect(view, SIGNAL(headerClicked(int)), SLOT(headerClicked(int)));
	connect(browseAction, SIGNAL(triggered()), this, SLOT(openFileManager()));
	connect(this, &MpdBrowsePage::requestFolderStorage, MPDConnection::self(), &MPDConnection::requestFolderStorage, Qt::QueuedConnection);
	connect(MPDConnection::self(), &MPDConnection::folderStorage, this, &MpdBrowsePage::openServerFolder);
	connect(MPDConnection::self(), SIGNAL(updatingFileList()), view, SLOT(updating()));
	connect(MPDConnection::self(), SIGNAL(updatedFileList()), view, SLOT(updated()));
	connect(MPDConnection::self(), SIGNAL(updatingDatabase()), view, SLOT(updating()));
	connect(MPDConnection::self(), SIGNAL(updatedDatabase()), view, SLOT(updated()));
	Configuration config(metaObject()->className());
	view->setMode(ItemView::Mode_DetailedTree);
	view->load(config);
	MenuButton* menu = new MenuButton(this);
	menu->addActions(createViewActions(QList<ItemView::Mode>() << ItemView::Mode_BasicTree << ItemView::Mode_SimpleTree
	                                                           << ItemView::Mode_DetailedTree));
	menu->addSeparator();
	auto* covers = new QAction(tr("Show Folder Covers"), menu);
	covers->setCheckable(true);
	covers->setChecked(config.get("FolderCovers", true));
	model.setThumbnails(covers->isChecked());
	connect(covers, &QAction::toggled, &model, &BrowseModel::setThumbnails);
	menu->addAction(covers);
	auto* sizes = new QMenu(tr("Cover Size"), menu);
	auto* group = new QActionGroup(sizes);
	const QList<int> options{24, 32, 48, 64, 96, 128};
	const int saved = config.get("FolderCoverSize", model.thumbnailSize());
	if (options.contains(saved)) {
		model.setThumbnailSize(saved);
	}
	for (int size : options) {
		auto* action = sizes->addAction(tr("%1 px").arg(size));
		group->addAction(action);
		action->setCheckable(true);
		action->setChecked(size == model.thumbnailSize());
		connect(action, &QAction::triggered, this, [this, size]() { model.setThumbnailSize(size); });
	}
	sizes->menuAction()->setEnabled(covers->isChecked());
	connect(covers, &QAction::toggled, sizes->menuAction(), &QAction::setEnabled);
	menu->addAction(sizes->menuAction());
	view->setUniformRowHeights(false);
	init(ReplacePlayQueue | AppendToPlayQueue, QList<QWidget*>() << menu);

	view->addAction(StdActions::self()->addToStoredPlaylistAction);
	view->addAction(CustomActions::self());
#ifdef TagLib_FOUND
#ifdef ENABLE_DEVICES_SUPPORT
	view->addAction(StdActions::self()->copyToDeviceAction);
#endif
	view->addAction(StdActions::self()->organiseFilesAction);
	view->addAction(StdActions::self()->editTagsAction);
#ifdef ENABLE_REPLAYGAIN_SUPPORT
	view->addAction(StdActions::self()->replaygainAction);
#endif// TagLib_FOUND
#endif
	view->addAction(browseAction);
	view->addSeparator();
	view->addAction(updateFolderAction);
#ifdef ENABLE_DEVICES_SUPPORT
	view->addSeparator();
	view->addAction(StdActions::self()->deleteSongsAction);
#endif
	view->setModel(&model);
	for (auto* list : view->findChildren<QAbstractItemView*>()) {
		list->viewport()->installEventFilter(this);
	}
	connect(&model, &BrowseModel::branchChanging, this, [this]() {
		scrollX = view->view()->horizontalScrollBar()->value();
		scrollY = view->view()->verticalScrollBar()->value();
	});
	connect(&model, &BrowseModel::branchChanged, this, [this]() {
		auto* list = view->view();
		list->doItemsLayout();
		list->horizontalScrollBar()->setValue(scrollX);
		list->verticalScrollBar()->setValue(scrollY);
	});
	view->closeSearch();
	view->alwaysShowHeader();
	connect(view, SIGNAL(updateToPlayQueue(QModelIndex, bool)), this, SLOT(updateToPlayQueue(QModelIndex, bool)));
	view->setInfoText(tr("No folders? Looks like your MPD is not configured correctly."));
}

MpdBrowsePage::~MpdBrowsePage()
{
	Configuration config(metaObject()->className());
	config.set("FolderCoverSize", model.thumbnailSize());
	config.set("FolderCovers", model.thumbnailsEnabled());
	view->save(config);
}

void MpdBrowsePage::showEvent(QShowEvent* e)
{
	view->focusView();
	SinglePageWidget::showEvent(e);
	model.setEnabled(true);
	model.load();
}

void MpdBrowsePage::controlActions()
{
	QModelIndexList selected = view->selectedIndexes(false);// Dont need sorted selection here...
	bool enable = selected.count() > 0;
	bool trackSelected = false;
	bool folderSelected = false;

	for (const QModelIndex& idx : selected) {
		if (static_cast<BrowseModel::Item*>(idx.internalPointer())->isFolder()) {
			folderSelected = true;
		}
		else {
			trackSelected = true;
		}
	}

	StdActions::self()->enableAddToPlayQueue(enable);
	StdActions::self()->addToStoredPlaylistAction->setEnabled(enable);
	bool fileActions = trackSelected && !folderSelected && MPDConnection::self()->getDetails().dirReadable;
	CustomActions::self()->setEnabled(fileActions);
#ifdef TagLib_FOUND
	StdActions::self()->organiseFilesAction->setEnabled(fileActions);
	StdActions::self()->editTagsAction->setEnabled(StdActions::self()->organiseFilesAction->isEnabled());
#ifdef ENABLE_REPLAYGAIN_SUPPORT
	StdActions::self()->replaygainAction->setEnabled(StdActions::self()->organiseFilesAction->isEnabled());
#endif
#ifdef ENABLE_DEVICES_SUPPORT
	StdActions::self()->deleteSongsAction->setEnabled(StdActions::self()->organiseFilesAction->isEnabled());
	StdActions::self()->copyToDeviceAction->setEnabled(StdActions::self()->organiseFilesAction->isEnabled());
#endif
#endif// TagLib_FOUND

	const bool singleFolder = selected.count() == 1 && folderSelected;
	browseAction->setEnabled(singleFolder);
	const bool canScan = singleFolder && !MPDConnection::self()->isMopidy();
	updateFolderAction->setEnabled(canScan);
}

bool MpdBrowsePage::eventFilter(QObject* watched, QEvent* event)
{
	if (event->type() == QEvent::ContextMenu && watched == view->view()->viewport() && updateFolderAction->isEnabled()) {
		auto* context = static_cast<QContextMenuEvent*>(event);
		FolderMenu menu(view->view(), updateFolderAction, context->modifiers().testFlag(Qt::ShiftModifier));
		const QPersistentModelIndex original(view->view()->currentIndex());
		if (menu.exec(context->globalPos()) == menu.scanAction() && original.isValid() && original == view->view()->currentIndex()) {
			scanSelection(menu.rescan());
		}
		return true;
	}
	return SinglePageWidget::eventFilter(watched, event);
}

void MpdBrowsePage::scanSelection(bool rescan)
{
	const auto selected = view->selectedIndexes(false);
	if (selected.size() != 1) {
		return;
	}
	auto* item = static_cast<BrowseModel::Item*>(selected.first().internalPointer());
	if (item && item->isFolder()) {
		emit scanFolder(static_cast<BrowseModel::FolderItem*>(item)->getPath(), rescan);
	}
}

void MpdBrowsePage::itemDoubleClicked(const QModelIndex&)
{
	const QModelIndexList selected = view->selectedIndexes(false);// Dont need sorted selection here...
	if (1 != selected.size()) {
		return;//doubleclick should only have one selected item
	}

	if (!static_cast<BrowseModel::Item*>(selected.at(0).internalPointer())->isFolder()) {
		addSelectionToPlaylist();
	}
}

void MpdBrowsePage::openFileManager()
{
	const QModelIndexList selected = view->selectedIndexes(false);// Dont need sorted selection here...
	if (1 != selected.size()) {
		return;
	}

	BrowseModel::Item* item = static_cast<BrowseModel::Item*>(selected.at(0).internalPointer());
	if (item->isFolder()) {
		const auto relative = QDir::fromNativeSeparators(static_cast<BrowseModel::FolderItem*>(item)->getPath());
		if (!ServerFolder::validPath(relative)) {
			MessageBox::error(this, tr("Invalid server folder path."));
			return;
		}
		emit requestFolderStorage(relative);
	}
}

void MpdBrowsePage::openServerFolder(const QString& connection, const QString& path, const QString& storage, const QString& suffix)
{
	const auto details = MPDConnection::self()->getDetails();
	if (details.name != connection) {
		return;
	}

	Configuration config(MPDConnectionDetails::configGroupName(connection));
	QString target = ServerFolder::resolve(config.get("fileManagerRoot", QString()), path);
	if (target.isEmpty()) {
		target = ServerFolder::resolve(details.dir, path);
	}
	if (target.isEmpty() && !storage.isEmpty()) {
		const QString root = ServerFolder::localRoot(storage);
		// Do not probe a server-provided network share before the user approves it.
		const bool network = root.startsWith("//");
		if (network && config.get("approvedShare", QString()) != root) {
			const auto prompt = tr("Allow Cantata to access the network share %1 suggested by MPD?").arg(root.toHtmlEscaped());
			if (MessageBox::Yes != MessageBox::questionYesNo(this, prompt, tr("Open In File Manager"))) {
				return;
			}
		}
		target = ServerFolder::resolve(root, suffix);
		if (network && !target.isEmpty()) {
			config.set("approvedShare", root);
		}
	}
	if (target.isEmpty()) {
		const auto root = QFileDialog::getExistingDirectory(this, tr("Select the local root of the MPD music library"));
		if (root.isEmpty()) {
			return;
		}
		target = ServerFolder::resolve(root, path);
		if (target.isEmpty()) {
			MessageBox::error(this, tr("Folder not found: %1").arg(QDir(root).filePath(path)));
			return;
		}
		config.set("fileManagerRoot", root);
	}
	if (!QDesktopServices::openUrl(QUrl::fromLocalFile(target))) {
		MessageBox::error(this, tr("Could not open %1 in the file manager.").arg(target));
	}
}

void MpdBrowsePage::updateToPlayQueue(const QModelIndex& idx, bool replace)
{
	BrowseModel::Item* item = static_cast<BrowseModel::Item*>(idx.internalPointer());
	if (item->isFolder()) {
		emit add(QStringList() << MPDConnection::constDirPrefix + static_cast<BrowseModel::FolderItem*>(item)->getPath(),
		         replace ? MPDConnection::ReplaceAndplay : MPDConnection::Append, 0, false);
	}
}

void MpdBrowsePage::headerClicked(int level)
{
	if (0 == level) {
		emit close();
	}
}

QList<Song> MpdBrowsePage::selectedSongs(bool allowPlaylists) const
{
	return model.songs(view->selectedIndexes(), allowPlaylists);
}

QStringList MpdBrowsePage::selectedFiles(bool allowPlaylists) const
{
	QList<Song> songs = selectedSongs(allowPlaylists);
	QStringList files;
	for (const Song& s : songs) {
		files.append(s.file);
	}
	return files;
}

void MpdBrowsePage::addSelectionToPlaylist(const QString& name, int action, quint8 priority, bool decreasePriority)
{
	QModelIndexList selected = view->selectedIndexes();
	QStringList dirs;
	QStringList files;

	for (const QModelIndex& idx : selected) {
		if (static_cast<BrowseModel::Item*>(idx.internalPointer())->isFolder()) {
			files += static_cast<BrowseModel::FolderItem*>(idx.internalPointer())->allEntries(false);
		}
		else {
			files.append(static_cast<BrowseModel::TrackItem*>(idx.internalPointer())->getSong().file);
		}
	}

	if (!files.isEmpty()) {
		if (name.isEmpty()) {
			emit add(files, action, priority, decreasePriority);
		}
		else {
			emit addSongsToPlaylist(name, files);
		}
		view->clearSelection();
	}
}

#ifdef ENABLE_DEVICES_SUPPORT
void MpdBrowsePage::addSelectionToDevice(const QString& udi)
{
	QList<Song> songs = selectedSongs();

	if (!songs.isEmpty()) {
		emit addToDevice(QString(), udi, songs);
		view->clearSelection();
	}
}

void MpdBrowsePage::deleteSongs()
{
	QList<Song> songs = selectedSongs();

	if (!songs.isEmpty()) {
		if (MessageBox::Yes == MessageBox::warningYesNo(this, tr("Are you sure you wish to delete the selected songs?\n\nThis cannot be undone."), tr("Delete Songs"), StdGuiItem::del(), StdGuiItem::cancel())) {
			emit deleteSongs(QString(), songs);
		}
		view->clearSelection();
	}
}
#endif

#include "moc_mpdbrowsepage.cpp"
