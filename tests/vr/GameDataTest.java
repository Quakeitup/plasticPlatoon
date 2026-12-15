// SPDX-License-Identifier: GPL-2.0-or-later
package org.plasticplatoon.vr;

import java.io.File;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.attribute.FileTime;
import java.util.zip.ZipFile;
import java.util.zip.ZipEntry;

// Run with -ea, the signed APK and an empty scratch directory.
public final class GameDataTest {
    public static void main(String[] args) throws Exception {
        File dir = new File(args[1]);
        Path base = dir.toPath().resolve("baseq2");
        if (Files.exists(base)) throw new IllegalStateException("Use an empty directory");
        GameData.install(args[0], dir);
        int count = 0;
        try (ZipFile zip = new ZipFile(args[0])) {
            for (ZipEntry entry : java.util.Collections.list(zip.entries())) {
                if (!entry.getName().startsWith("assets/baseq2/")) continue;
                Path data = dir.toPath().resolve(entry.getName().substring(7));
                assert Files.size(data) == entry.getSize();
                count++;
            }
        }
        Path main = base.resolve("plastic-platoon.pk3");
        try (ZipFile data = new ZipFile(main.toFile())) {
            for (String name : new String[]{"models/vr/hand_r.md2", "models/vr/hand_l.md2",
                                           "models/vr/cockpit.md2", "models/vr/cockpit.png",
                                           "models/objects/grapple/hook.md2", "models/objects/grapple/hook.png",
                                           "models/objects/grapple/rope.md2", "models/objects/grapple/hemp.png",
                                           "models/objects/firecracker/tris.md2", "models/objects/firecracker/skin.png",
                                           "models/vr/needle.md2", "pics/tank_heading.png",
                                           "models/vr/wand.md2", "models/vr/grenade.md2",
                                           "models/weapons/v_machn/skin.png", "players/soldier/w_blaster.md2"}) {
                assert data.getEntry(name) != null && data.getEntry(name).getSize() > 0 : name;
            }
        }
        Path map = base.resolve("operation-nightlight.pk3");
        Path config = base.resolve("config.cfg");
        Path save = base.resolve("save/current/server.ssv");
        Files.createDirectories(save.getParent());
        Files.write(config, new byte[]{42});
        Files.write(save, new byte[]{12});
        long size = Files.size(map);
        Files.write(map, new byte[]{0});
        Files.setLastModifiedTime(main, FileTime.fromMillis(100000));
        GameData.install(args[0], dir);
        assert Files.getLastModifiedTime(main).toMillis() == 100000;
        assert Files.size(map) == size;
        assert Files.readAllBytes(config)[0] == 42;
        assert Files.readAllBytes(save)[0] == 12;
        System.out.println("APK data install and repair passed for " + count + " files");
    }
}
