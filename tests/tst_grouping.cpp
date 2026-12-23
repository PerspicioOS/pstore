// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "grouping.h"

#include <QTest>

static Offer make(const char *format, const char *ref, const char *id, const char *name, const char *home = "")
{
    Offer o;
    o.format = format;
    o.ref = ref;
    o.appId = id;
    o.name = name;
    o.homepage = home;
    o.origin = o.format == "deb" ? "debian" : "flathub";
    return o;
}

class TestGrouping : public QObject
{
    Q_OBJECT
private slots:
    void sameIdentifier()
    {
        // O Debian escreve "vlc" em minúsculas e às vezes acrescenta ".desktop"
        const auto apps = groupOffers({make("deb", "vlc", "org.videolan.vlc.desktop", "VLC"),
                                       make("flatpak", "app/org.videolan.VLC/x86_64/stable", "org.videolan.VLC", "VLC media player")});
        QCOMPARE(apps.size(), size_t(1));
        QCOMPARE(apps[0].offers.size(), size_t(2));
        QCOMPARE(apps[0].offers[0].format, std::string("deb"));
    }
    void similarNamesStaySeparate()
    {
        const auto apps = groupOffers({make("deb", "vlc", "org.videolan.vlc", "VLC"), make("flatpak", "app/a/x/s", "org.example.VlcNotes", "VLC Notes"),
                                       make("flatpak", "app/b/x/s", "org.example.Outro", "VLC")});
        QCOMPARE(apps.size(), size_t(3));       // nem o nome idêntico basta
    }
    void nameAndHomepage()
    {
        const auto apps = groupOffers({make("deb", "foo", "foo.desktop", "Foo", "http://www.foo.org/"),
                                       make("flatpak", "app/org.foo.Foo/x/s", "org.foo.Foo", "Foo", "https://foo.org")});
        QCOMPARE(apps.size(), size_t(1));
    }
    void ambiguousHomepageDoesNotGroup()
    {
        const auto apps = groupOffers({make("deb", "foo", "foo.desktop", "Foo", "https://foo.org"),
                                       make("flatpak", "app/org.foo.Foo/x/s", "org.foo.Foo", "Foo", "https://foo.org"),
                                       make("flatpak", "app/org.foo.Dev/x/s", "org.foo.Dev", "Foo", "https://foo.org")});
        QCOMPARE(apps.size(), size_t(3));
    }
    void providedIdentifier()
    {
        Offer f = make("flatpak", "app/org.new.App/x/s", "org.new.App", "App novo");
        f.providedIds = {"oldapp.desktop"};
        QCOMPARE(groupOffers({make("deb", "oldapp", "oldapp.desktop", "App antigo"), f}).size(), size_t(1));
    }
    void knownEquivalence()
    {
        const auto apps = groupOffers({make("deb", "blender", "blender.desktop", "Blender"), make("flatpak", "app/org.blender.Blender/x/s", "org.blender.Blender", "Blender"),
                                       make("deb", "calibre", "calibre-ebook-edit.desktop", "Editor"), make("deb", "calibre", "calibre-gui.desktop", "calibre"),
                                       make("flatpak", "app/com.calibre_ebook.calibre/x/s", "com.calibre_ebook.calibre", "calibre")});
        QCOMPARE(apps.size(), size_t(3));       // Blender, calibre e o editor do calibre
    }
    void wholeDesktopDoesNotReplaceApp()
    {
        const auto apps = groupOffers({make("deb", "ambiente-completo", "nemo.desktop", "Nemo"), make("deb", "nemo", "nemo.desktop", "Nemo")});
        QCOMPARE(apps.size(), size_t(1));
        QCOMPARE(apps[0].offers.size(), size_t(1));
        QCOMPARE(apps[0].offers[0].ref, std::string("nemo"));
    }
    void repeatedOffers()
    {
        // O mesmo pacote em "main" e "updates"; o mesmo Flatpak em dois remotos continua separado por origem
        Offer other = make("flatpak", "app/a.b.C/x/s", "a.b.C", "C");
        other.origin = "beta";
        const auto apps = groupOffers({make("deb", "c", "a.b.C", "C"), make("deb", "c", "a.b.C", "C"), make("flatpak", "app/a.b.C/x/s", "a.b.C", "C"), other});
        QCOMPARE(apps.size(), size_t(1));
        QCOMPARE(apps[0].offers.size(), size_t(3));
    }
};
QTEST_GUILESS_MAIN(TestGrouping)
#include "tst_grouping.moc"
