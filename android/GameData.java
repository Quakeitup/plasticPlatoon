// SPDX-License-Identifier: GPL-2.0-or-later
package org.plasticplatoon.vr;

import java.io.File;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.StandardCopyOption;
import java.util.Enumeration;
import java.util.Properties;
import java.util.zip.CRC32;
import java.util.zip.ZipEntry;
import java.util.zip.ZipFile;

/** Materialize the APK's game archives for the engine's seekable POSIX I/O. */
final class GameData {
    private static final String PREFIX = "assets/baseq2/";

    static void install(String apk, File files) throws IOException {
        Path root = files.toPath().resolve("baseq2");
        Path index = files.toPath().resolve("installed.properties");
        Properties installed = new Properties();
        if (Files.isRegularFile(index)) {
            try (InputStream in = Files.newInputStream(index)) {
                installed.load(in);
            }
        }

        boolean changed = false;
        try (ZipFile zip = new ZipFile(apk)) {
            if (zip.getEntry(PREFIX + "plastic-platoon.pk3") == null) {
                throw new IOException("Missing Plastic Platoon data in APK");
            }
            Enumeration<? extends ZipEntry> entries = zip.entries();
            while (entries.hasMoreElements()) {
                ZipEntry entry = entries.nextElement();
                if (!entry.getName().startsWith(PREFIX) || entry.isDirectory()) continue;
                String name = entry.getName().substring(PREFIX.length());
                Path target = root.resolve(name).normalize();
                if (!target.startsWith(root)) throw new IOException("Invalid game data path");
                String checksum = Long.toString(entry.getCrc());
                if (checksum.equals(installed.getProperty(name)) && Files.isRegularFile(target)
                        && Files.size(target) == entry.getSize()) continue;

                Files.createDirectories(target.getParent());
                Path temp = target.resolveSibling(target.getFileName() + ".installing");
                CRC32 crc = new CRC32();
                try (InputStream in = zip.getInputStream(entry);
                        OutputStream out = Files.newOutputStream(temp)) {
                    byte[] block = new byte[128 * 1024];
                    int n;
                    while ((n = in.read(block)) != -1) {
                        out.write(block, 0, n);
                        crc.update(block, 0, n);
                    }
                }
                if (crc.getValue() != entry.getCrc()) throw new IOException("Bad checksum for " + name);
                Files.move(temp, target, StandardCopyOption.REPLACE_EXISTING);
                installed.setProperty(name, checksum);
                changed = true;
            }
        }
        if (changed) {
            Path temp = files.toPath().resolve("installed.tmp");
            try (OutputStream out = Files.newOutputStream(temp)) {
                installed.store(out, null);
            }
            Files.move(temp, index, StandardCopyOption.REPLACE_EXISTING);
        }
    }
}
