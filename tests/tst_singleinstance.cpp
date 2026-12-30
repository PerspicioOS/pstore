// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "app/singleinstance.h"

#include <QLocalSocket>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <thread>

using namespace Qt::StringLiterals;

class TestSingleInstance : public QObject
{
    Q_OBJECT

    QTemporaryDir dir;

private slots:
    void initTestCase() { qputenv("XDG_RUNTIME_DIR", dir.path().toUtf8()); }

    void showApp()
    {
        QVERIFY(!SingleInstance::sendToRunning({}, {}, u"org.blender.blender"_s));     // nenhuma aberta
        SingleInstance instance;
        QVERIFY(instance.listen());
        QSignalSpy requested(&instance, &SingleInstance::requested);
        bool sent = false;
        std::thread other([&sent] { sent = SingleInstance::sendToRunning({}, {}, u"org.blender.blender"_s); });
        QTRY_COMPARE(requested.size(), 1);
        other.join();
        QVERIFY(sent);
        QCOMPARE(requested.at(0), (QVariantList{QString(), QString(), u"org.blender.blender"_s}));
    }

    void olderClient()
    {
        // Uma PStore anterior, ainda aberta ou chamando esta, não envia "app"
        SingleInstance instance;
        QVERIFY(instance.listen());
        QSignalSpy requested(&instance, &SingleInstance::requested);
        QLocalSocket socket;
        socket.connectToServer(SingleInstance::socketPath());
        QVERIFY(socket.waitForConnected(1000));
        socket.write("{\"import\":\"/a.AppImage\",\"run\":\"\"}\n");
        QTRY_COMPARE(requested.size(), 1);
        QCOMPARE(requested.at(0), (QVariantList{u"/a.AppImage"_s, QString(), QString()}));
    }
};

QTEST_GUILESS_MAIN(TestSingleInstance)
#include "tst_singleinstance.moc"
