package com.company.esp32.alerts.app

import android.os.Bundle
import android.widget.Toast
import androidx.appcompat.app.AppCompatActivity
import androidx.preference.Preference
import androidx.preference.PreferenceFragmentCompat
import androidx.preference.PreferenceManager
import com.company.esp32.alerts.R
import java.util.regex.Pattern

class HealthPermissionsRationaleActivity : AppCompatActivity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        // Optional: kurze Info anzeigen, wie Schritte aus T-Watch-S3 in Health Connect landen
        finish()
    }
}
