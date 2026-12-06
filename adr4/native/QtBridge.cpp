// Reads Audacity 4's play position from inside the Audacity process.
//
// Audacity 4 extensions have no play-position API, so this creates the same
// QML model the playback toolbar uses (Audacity.ProjectScene /
// PlaybackToolBarModel) in the main window's QML engine, and reads the
// "currentValue" property of its time item: the play position in seconds.
// These are Audacity internals and may change in a future version.

#include "QtBridge.h"

#include <algorithm>

#include <QAbstractItemModel>
#include <QCoreApplication>
#include <QGuiApplication>
#include <QMetaObject>
#include <QPointer>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QVariantMap>
#include <QWindow>

namespace {

QPointer<QWindow> sMainWindow;
QPointer<QObject> sToolbarModel;
QPointer<QObject> sTimeItem;

bool IsMainCandidate(QWindow *w)
{
   return w && w->isVisible() && w->inherits("QQuickWindow") &&
      w->type() == Qt::Window && !w->transientParent();
}

QWindow *FindMainWindow()
{
   // The menu item was just used, so the focused window is normally the one.
   QWindow *focus = QGuiApplication::focusWindow();
   if (IsMainCandidate(focus))
      return focus;

   QWindow *best = nullptr;
   int bestArea = 0;
   for (QWindow *w : QGuiApplication::topLevelWindows()) {
      if (!IsMainCandidate(w))
         continue;
      const int area = w->width() * w->height();
      if (area > bestArea) {
         best = w;
         bestArea = area;
      }
   }
   return best;
}

QQmlEngine *EngineFor(QWindow *window)
{
   if (QQmlEngine *engine = qmlEngine(window))
      return engine;
   if (QQmlContext *context = QQmlEngine::contextForObject(window))
      return context->engine();
   return nullptr;
}

QObject *FindTimeItem(QObject *model)
{
   auto *list = qobject_cast<QAbstractItemModel *>(model);
   if (!list)
      return nullptr;
   for (int row = 0; row < list->rowCount(); ++row) {
      QVariantMap entry;
      QMetaObject::invokeMethod(model, "get",
         Q_RETURN_ARG(QVariantMap, entry), Q_ARG(int, row));
      QObject *item = entry.value(QStringLiteral("item")).value<QObject *>();
      if (!item)
         continue;
      const QMetaObject *meta = item->metaObject();
      if (meta->indexOfProperty("currentValue") >= 0 &&
          meta->indexOfProperty("currentFormat") >= 0)
         return item;
   }
   return nullptr;
}

} // namespace

namespace qtbridge {

void RunOnGuiThread(void (*fn)())
{
   QMetaObject::invokeMethod(QCoreApplication::instance(), [fn] { fn(); },
                             Qt::QueuedConnection);
}

void *FindMainWindowHandle()
{
   if (!sMainWindow || !sMainWindow->isVisible())
      sMainWindow = FindMainWindow();
   return sMainWindow ? reinterpret_cast<void *>(sMainWindow->winId()) : nullptr;
}

bool AttachPlayhead(std::wstring &error)
{
   if (sTimeItem)
      return true;

   QWindow *window = sMainWindow ? sMainWindow.data() : FindMainWindow();
   if (!window) {
      error = L"Could not find Audacity's main window.";
      return false;
   }
   sMainWindow = window;

   QQmlEngine *engine = EngineFor(window);
   if (!engine) {
      error = L"Could not reach Audacity's QML engine.";
      return false;
   }

   QQmlComponent component(engine);
   component.setData(
      "import QtQuick\n"
      "import Audacity.ProjectScene 1.0\n"
      "PlaybackToolBarModel {}\n",
      QUrl(QStringLiteral("adr-video-playhead.qml")));
   QObject *model = component.create(engine->rootContext());
   if (!model) {
      error = L"This Audacity version has no playback toolbar model: " +
         component.errorString().toStdWString();
      return false;
   }
   model->setParent(window); // dies with the window
   QMetaObject::invokeMethod(model, "load");
   sToolbarModel = model;

   sTimeItem = FindTimeItem(model);
   if (!sTimeItem) {
      error = L"No time display found in the playback toolbar. "
              L"If you removed it, add it back (toolbar customisation).";
      return false;
   }
   return true;
}

double PlayheadSeconds()
{
   if (!sTimeItem)
      return -1.0;
   bool ok = false;
   const double t = sTimeItem->property("currentValue").toDouble(&ok);
   return ok ? t : -1.0;
}

bool Seek(double seconds)
{
   // Writing the toolbar time seeks (PlaybackToolBarTimeItem::setCurrentValue).
   return sTimeItem && sTimeItem->setProperty("currentValue", std::max(0.0, seconds));
}

bool ImportAudio(const std::wstring &path, double startTime, std::wstring &error)
{
   QWindow *window = sMainWindow ? sMainWindow.data() : FindMainWindow();
   QQmlEngine *engine = window ? EngineFor(window) : nullptr;
   if (!engine) {
      error = L"Could not reach Audacity's main window.";
      return false;
   }
   // Same steps as Audacity's own drop-to-import (ImportDropArea.qml), with
   // the drop "below the tracks" so a new track is made.
   QQmlComponent component(engine);
   component.setData(
      "import QtQuick\n"
      "import Audacity.ProjectScene 1.0\n"
      "DropController {\n"
      "  function adrImport(path, startTime) {\n"
      "    startImportSession()\n"
      "    probeAudioFiles([path])\n"
      "    const count = requiredTracksCount()\n"
      "    if (count > 0) {\n"
      "      prepareConditionalTracks(-1, count)\n"
      "      handleDroppedFiles(draggedTracksIds(-1, count), startTime)\n"
      "    }\n"
      "    endImportSession()\n"
      "    return count\n"
      "  }\n"
      "}\n",
      QUrl(QStringLiteral("adr-video-import.qml")));
   QObject *importer = component.create(engine->rootContext());
   if (!importer) {
      error = L"This Audacity version can't import from extensions: " +
         component.errorString().toStdWString();
      return false;
   }
   QVariant tracks;
   const bool invoked = QMetaObject::invokeMethod(importer, "adrImport",
      Q_RETURN_ARG(QVariant, tracks),
      Q_ARG(QVariant, QVariant(QString::fromStdWString(path))),
      Q_ARG(QVariant, QVariant(startTime)));
   importer->deleteLater();
   if (!invoked || tracks.toInt() <= 0) {
      error = L"Audacity could not import " + path;
      return false;
   }
   return true;
}

} // namespace qtbridge
