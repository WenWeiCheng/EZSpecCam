#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

#include <functional>
#include <optional>

class ICameraDriver;

namespace app::plugins
{

struct Entry
{
    QString filePath;
    QStringList cameraIds;
    ICameraDriver *instance = nullptr;
};

using LoadFailedCallback = std::function<void(const QString &filePath, const QString &error)>;
using ScanProgressCallback = std::function<void(int current, int total, const QString &currentFile)>;

void setExtraRoots(const QStringList &roots);
void setLoadFailedCallback(LoadFailedCallback cb);
void setScanProgressCallback(ScanProgressCallback cb);
int  scanDefaultRoots();
int  scan(const QStringList &roots);
//! 返回一份快照；扫描线程增删插件时不会把调用方手里的快照改掉
QVector<Entry> entries();
//! 返回入口的副本；扫描线程替换列表时调用方手里的副本仍然有效
std::optional<Entry> findByCamera(const QString &cameraId);
QStringList enumerateCameras();
void unloadAll();

}
