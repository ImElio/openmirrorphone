/*
 * OpenMirrorPhone, a screen mirroring receiver for Windows and its Android companion
 * Copyright (c) 2026 ImElio and contributors
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License, version 3,
 * as published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <https://www.gnu.org/licenses/>.
 */

package com.imelio.openmirrorphone.pairing;

import java.io.DataOutputStream;
import java.io.IOException;
import java.security.GeneralSecurityException;
import java.security.MessageDigest;
import java.security.cert.CertificateException;
import java.security.cert.X509Certificate;
import java.util.regex.Pattern;

import javax.net.ssl.SSLContext;
import javax.net.ssl.SSLSocket;
import javax.net.ssl.TrustManager;
import javax.net.ssl.X509TrustManager;

/** Credentials obtained from the Windows QR or from its copy button, kept in memory. */
public final class ReceiverPairing {
    private static final Pattern CODE = Pattern.compile(
            "omph1:([0-9]{1,3}(?:\\.[0-9]{1,3}){3}):([0-9]{1,5}):([a-f0-9]{64}):([a-f0-9]{32})");
    private final String address;
    private final byte[] fingerprint;
    private final byte[] key;

    private ReceiverPairing(String address, byte[] fingerprint, byte[] key) {
        this.address = address;
        this.fingerprint = fingerprint;
        this.key = key;
    }

    public static ReceiverPairing parse(String code) {
        if (code == null || code.length() > 128) return null;
        java.util.regex.Matcher match = CODE.matcher(code.trim());
        if (!match.matches()) return null;
        String ip = match.group(1);
        for (String part : ip.split("\\.")) {
            if (Integer.parseInt(part) > 255) return null;
        }
        int port = Integer.parseInt(match.group(2));
        if (port < 1 || port > 65535) return null;
        return new ReceiverPairing(ip + ":" + port, decodeHex(match.group(3)), decodeHex(match.group(4)));
    }

    public String address() {
        return address;
    }

    public SSLSocket openSocket() throws GeneralSecurityException, IOException {
        SSLContext context = SSLContext.getInstance("TLS");
        context.init(null, new TrustManager[]{new X509TrustManager() {
            @Override
            public void checkServerTrusted(X509Certificate[] chain, String authType) throws CertificateException {
                if (chain == null || chain.length == 0) throw new CertificateException("Missing receiver identity.");
                X509Certificate leaf = chain[0];
                leaf.checkValidity();
                try {
                    byte[] actual = MessageDigest.getInstance("SHA-256").digest(leaf.getEncoded());
                    if (!MessageDigest.isEqual(fingerprint, actual)) {
                        throw new CertificateException("The PC identity changed. Scan its new pairing QR.");
                    }
                } catch (java.security.NoSuchAlgorithmException error) {
                    throw new CertificateException(error);
                }
            }

            @Override
            public void checkClientTrusted(X509Certificate[] chain, String authType) throws CertificateException {
                throw new CertificateException("Client certificates are not accepted.");
            }

            @Override
            public X509Certificate[] getAcceptedIssuers() {
                return new X509Certificate[0];
            }
        }}, null);
        return (SSLSocket) context.getSocketFactory().createSocket();
    }

    public void writeAuthorization(DataOutputStream output) throws IOException {
        output.writeBytes("OMPH");
        output.writeInt(3);
        output.write(key);
        output.flush();
    }

    private static byte[] decodeHex(String hex) {
        byte[] bytes = new byte[hex.length() / 2];
        for (int i = 0; i < bytes.length; i++) {
            bytes[i] = (byte) ((Character.digit(hex.charAt(i * 2), 16) << 4)
                    | Character.digit(hex.charAt(i * 2 + 1), 16));
        }
        return bytes;
    }
}
