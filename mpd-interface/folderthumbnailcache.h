// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "folderartwork.h"
#include <QFile>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QSaveFile>
#include <QUuid>

// Used only on the MPD worker thread. File names never contain server paths.
class FolderThumbnailCache {
public:
	FolderThumbnailCache(const QString& root, const QString& server)
	{
		if (!root.isEmpty()) {
			const auto directory = QDir(root).filePath(key(server));
			if (QDir().mkpath(directory)) {
				dir = directory;
			}
		}
	}

	bool load(const QString& path, QImage& image) const
	{
		if (dir.isEmpty()) {
			return false;
		}
		QFile file(base(path) + ".thumb");
		if (!file.open(QIODevice::ReadOnly) || file.read(32) != revision(path)) {
			return false;
		}
		const auto kind = file.read(1);
		if (kind == "N") {
			image = {};
			return QFileInfo(file).lastModified().addSecs(86400) > QDateTime::currentDateTime();
		}
		if (kind != "J" || file.size() > 1024 * 1024) {
			return false;
		}
		image = QImage::fromData(file.readAll(), "JPEG");
		return image.size() == QSize(FolderArtwork::edge, FolderArtwork::edge);
	}

	void save(const QString& path, const QImage& image) const
	{
		if (dir.isEmpty()) {
			return;
		}
		QSaveFile file(base(path) + ".thumb");
		if (file.open(QIODevice::WriteOnly) && file.write(revision(path)) == 32
		    && file.write(image.isNull() ? "N" : "J", 1) == 1
		    && (image.isNull() || image.save(&file, "JPEG", 90))) {
			file.commit();
		}
	}

	void invalidate(QString path) const
	{
		if (dir.isEmpty() || path.isEmpty()) {
			return;
		}
		// One marker invalidates even unopened descendants without walking the library.
		QSaveFile marker(base(path) + ".rev");
		if (marker.open(QIODevice::WriteOnly) && marker.write(QUuid::createUuid().toRfc4122()) == 16) {
			marker.commit();
		}
		// Parent collages may also include the changed folder.
		while (!path.isEmpty()) {
			QFile::remove(base(path) + ".thumb");
			path = parent(path);
		}
	}

private:
	static QString parent(const QString& path)
	{
		const auto slash = path.lastIndexOf('/');
		return slash < 0 ? QString() : path.left(slash);
	}

	static QString key(const QString& text)
	{
		return QString::fromLatin1(QCryptographicHash::hash(text.toUtf8(), QCryptographicHash::Sha256).toHex());
	}

	QString base(const QString& path) const { return QDir(dir).filePath(key(path)); }

	QByteArray revision(QString path) const
	{
		QCryptographicHash hash(QCryptographicHash::Sha256);
		while (!path.isEmpty()) {
			QFile marker(base(path) + ".rev");
			if (marker.open(QIODevice::ReadOnly)) {
				hash.addData(marker.read(16));
			}
			path = parent(path);
		}
		return hash.result();
	}

	QString dir;
};
