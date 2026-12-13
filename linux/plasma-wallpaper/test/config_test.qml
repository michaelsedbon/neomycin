// SPDX-License-Identifier: GPL-3.0-or-later
//
// Loads the settings page (contents/ui/config.qml) the way Plasma's
// System Settings does (kcm_screenlocker WallpaperConfig.qml, Plasma 6):
// createObject with configDialog, wallpaperConfiguration and the cfg_ keys
// as initial properties, then checks a cfg_ change signal reaches the config.
// Exits 0 on pass, 1 on fail.
//
//   QT_QPA_PLATFORM=offscreen QT_FORCE_STDERR_LOGGING=1 \
//     /usr/lib64/qt6/bin/qml linux/plasma-wallpaper/test/config_test.qml

import QtQuick
import org.kde.kirigami as Kirigami

Item {
    id: appearanceRoot
    width: 600
    height: 400

    // config.qml binds twinFormLayouts to an unqualified parentLayout,
    // which System Settings provides from the surrounding page.
    Kirigami.FormLayout { id: parentLayout }

    // Stands in for the QObjects System Settings passes (the KCM and its
    // KConfigPropertyMap). A plain JS object would be copied on assignment,
    // so identity checks need a QObject.
    QtObject { id: fakeConfig; objectName: "fakeConfig" }

    Component.onCompleted: {
        let failures = 0;
        const check = (ok, what) => {
            console.info((ok ? "ok   " : "FAIL ") + what);
            if (!ok) failures++;
        };

        const comp = Qt.createComponent(Qt.resolvedUrl("../neomycin.dnamatrix/contents/ui/config.qml"));
        check(comp.status === Component.Ready, "component loads" + (comp.status === Component.Error ? ": " + comp.errorString() : ""));
        if (comp.status !== Component.Ready) Qt.exit(1);

        // The same initial properties System Settings passes.
        const props = {
            "configDialog": fakeConfig,
            "wallpaperConfiguration": fakeConfig,
            "cfg_FontSize": 16,
            "cfg_MotifChance": 35,
            "cfg_MaxMotifs": 3,
            "cfg_Labels": true,
            "cfg_Delay": 7,
            "cfg_BackgroundColor": "#000000"
        };
        let page = null;
        try {
            page = comp.createObject(appearanceRoot, props);
        } catch (e) {
            check(false, "createObject threw: " + e);
        }
        check(page !== null, "page created");
        if (!page) Qt.exit(1);

        check(page.configDialog === fakeConfig, "configDialog received");
        check(page.wallpaperConfiguration === fakeConfig, "wallpaperConfiguration received");
        check(page.cfg_FontSize === 16, "cfg_FontSize initial value is 16 (got " + page.cfg_FontSize + ")");

        // System Settings connects cfg_<key>Changed to write the value back.
        let wrote = -1;
        page.cfg_FontSizeChanged.connect(() => { wrote = page.cfg_FontSize; });
        page.cfg_FontSize = 21;
        check(wrote === 21, "cfg_FontSizeChanged fires on edit (got " + wrote + ")");

        console.info(failures === 0 ? "PASS" : "FAIL (" + failures + ")");
        Qt.exit(failures === 0 ? 0 : 1);
    }
}
