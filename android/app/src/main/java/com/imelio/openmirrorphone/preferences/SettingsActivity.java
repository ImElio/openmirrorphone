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

package com.imelio.openmirrorphone.preferences;

import android.app.Activity;
import android.content.SharedPreferences;
import android.content.res.ColorStateList;
import android.graphics.drawable.RippleDrawable;
import android.content.Intent;
import android.os.Bundle;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.widget.LinearLayout;
import android.widget.Switch;
import android.widget.TextView;

import com.imelio.openmirrorphone.R;
import com.imelio.openmirrorphone.help.HelpActivity;
import com.imelio.openmirrorphone.ui.Ui;
import com.imelio.openmirrorphone.updates.WhatsNewActivity;

/** Settings: help, release notes, and app information. */
public final class SettingsActivity extends Activity {

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        Ui.Screen screen = Ui.screen(this);
        LinearLayout page = screen.page;
        page.addView(Ui.header(this, getString(R.string.settings_title)), Ui.matchWrap());

        page.addView(Ui.sectionLabel(this, getString(R.string.settings_capture)), Ui.matchWrap(this, 24));
        addSwitchPreference(page, R.string.setting_capture_audio_title, R.string.setting_capture_audio_text,
                AppPreferences.KEY_CAPTURE_APP_AUDIO, true);
        page.addView(Ui.divider(this), new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, Ui.dp(this, 1)));
        addSwitchPreference(page, R.string.setting_remember_address_title, R.string.setting_remember_address_text,
                AppPreferences.KEY_REMEMBER_PC_ADDRESS, true);

        // Help
        page.addView(Ui.sectionLabel(this, getString(R.string.help_title)), Ui.matchWrap(this, 24));
        LinearLayout howRow = Ui.row(this, R.drawable.ic_help, getString(R.string.steps_title),
                getString(R.string.settings_help_text), Ui.chevron(this));
        howRow.setOnClickListener(v -> startActivity(new Intent(this, HelpActivity.class)));
        page.addView(howRow, Ui.matchWrap());

        // Latest stable release notes, fetched from GitHub.
        page.addView(Ui.divider(this), new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, Ui.dp(this, 1)));
        page.addView(Ui.sectionLabel(this, getString(R.string.settings_updates)), Ui.matchWrap(this, 24));
        LinearLayout whatsNew = Ui.row(this, R.drawable.ic_notification,
                getString(R.string.settings_whats_new_title), getString(R.string.settings_whats_new_text),
                Ui.chevron(this));
        whatsNew.setOnClickListener(v -> startActivity(new Intent(this, WhatsNewActivity.class)));
        page.addView(whatsNew, Ui.matchWrap());

        // About
        page.addView(Ui.divider(this), new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, Ui.dp(this, 1)));
        page.addView(Ui.sectionLabel(this, getString(R.string.settings_about)), Ui.matchWrap(this, 24));
        page.addView(Ui.row(this, R.drawable.ic_info, getString(R.string.app_name),
                getString(R.string.settings_version, Ui.versionName(this)), null), Ui.matchWrap());

        setContentView(screen.root);
    }

    private void addSwitchPreference(LinearLayout page, int titleId, int subtitleId,
                                     String key, boolean defaultValue) {
        SharedPreferences preferences = getSharedPreferences(AppPreferences.APP_STATE, MODE_PRIVATE);
        LinearLayout row = new LinearLayout(this);
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.setGravity(Gravity.CENTER_VERTICAL);
        row.setPadding(0, Ui.dp(this, 10), 0, Ui.dp(this, 10));
        row.setMinimumHeight(Ui.dp(this, 68));
        row.setBackground(new RippleDrawable(ColorStateList.valueOf(0x26FFFFFF), null,
                Ui.roundRect(this, 0xFFFFFFFF, 4)));

        TextView title = Ui.text(this, getString(titleId), 15, Ui.TEXT_PRIMARY, android.graphics.Typeface.BOLD);
        TextView subtitle = Ui.text(this, getString(subtitleId), 13, Ui.TEXT_SECONDARY,
                android.graphics.Typeface.NORMAL);
        subtitle.setPadding(0, Ui.dp(this, 3), 0, 0);
        LinearLayout labels = Ui.column(this, title, subtitle);
        labels.setPadding(0, 0, Ui.dp(this, 12), 0);
        row.addView(labels, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));

        Switch toggle = new Switch(this);
        toggle.setContentDescription(getString(titleId));
        toggle.setChecked(preferences.getBoolean(key, defaultValue));
        toggle.setOnCheckedChangeListener((button, checked) -> {
            preferences.edit().putBoolean(key, checked).apply();
            if (AppPreferences.KEY_REMEMBER_PC_ADDRESS.equals(key) && !checked) {
                preferences.edit().remove(AppPreferences.KEY_PC_ADDRESS).apply();
            }
        });
        row.addView(toggle, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT,
                ViewGroup.LayoutParams.WRAP_CONTENT));
        row.setOnClickListener(view -> toggle.setChecked(!toggle.isChecked()));
        page.addView(row, Ui.matchWrap());
    }
}
