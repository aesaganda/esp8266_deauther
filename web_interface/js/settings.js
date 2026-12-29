/* This software is licensed under the MIT License: https://github.com/spacehuhntech/esp8266_deauther */

var settingsJson = {};

function load() {
	getFile("settings.json", function (res) {
		try {
			settingsJson = JSON.parse(res);
		} catch (e) {
			showMessage("ERROR: invalid settings.json");
			return;
		}
		showMessage("connected");
		draw();
	});
}

function draw() {
	var html = "";
	for (var rawKey in settingsJson) {
		if (!Object.prototype.hasOwnProperty.call(settingsJson, rawKey)) continue;
		var key = esc(rawKey);
		var value = settingsJson[rawKey];
		var inputId = "setting_" + key;

		html += "<div class='row'>"
			+ "<div class='col-6'>"
			+ "<label class='settingName " + (typeof value == "boolean" ? "labelFix" : "") + "' for='" + inputId + "'>" + key + ":</label>"
			+ "</div>"
			+ "<div class='col-6'>";

		if (typeof value == "boolean") {
			html += "<label class='checkBoxContainer'><input type='checkbox' id='" + inputId + "' name='" + key + "' " + (value ? "checked" : "") + " onchange='save(" + JSON.stringify(rawKey) + ",!settingsJson[" + JSON.stringify(rawKey) + "])'><span class='checkmark'></span></label>";
		} else if (typeof value == "number") {
			html += "<input type='number' id='" + inputId + "' name='" + key + "' value=" + esc(value) + " onchange='save(" + JSON.stringify(rawKey) + ",parseInt(this.value, 10))'>";
		} else if (typeof value == "string") {
			if (rawKey == "password") {
				/* The device never sends the AP password back. Leave the field
				   blank to keep the current password; type a new one to change it. */
				html += "<input type='password' id='" + inputId + "' name='" + key + "' value='' autocomplete='new-password' placeholder='" + lang("setting_password_placeholder") + "' onchange='if (this.value.length > 0) save(\"password\", this.value)'>";
			} else {
				html += "<input type='text' id='" + inputId + "' name='" + key + "' value='" + esc(value) + "' " + (rawKey == "version" ? "readonly" : "") + " onchange='save(" + JSON.stringify(rawKey) + ",this.value)'>";
			}
		}

		html += "</div>"
			+ "</div>"
			+ "<div class='row'>"
			+ "<div class='col-12'>"
			+ "<p>" + lang("setting_" + key) + "</p>"
			+ "<hr>"
			+ "</div>"
			+ "</div>";
	}
	getE("settingsList").innerHTML = html;
}

function save(key, value) {
	if (key) {
		if (key == "password" && (value === undefined || value === null || String(value).length === 0)) return;
		if (typeof value == "number" && isNaN(value)) {
			showMessage("ERROR: invalid number");
			return;
		}
		settingsJson[key] = value;
		runCmd("set " + key + " " + quoteArg(value), function () {
			setTimeout(load, 200);
		}, function (err) {
			showMessage(err);
			load();
		});
	} else {
		runCmd("save settings", function (res) {
			load();
		});
	}
}

function wifiOff() {
	if (confirm(lang("confirm_wifi_off"))) {
		runCmd("stopap", function () {
			showMessage("ERROR: access point stopped");
		}, function (err) {
			showMessage(err);
		});
	}
}

function resetSettings() {
	if (confirm(lang("confirm_reset"))) {
		runCmd("reset", function () {
			/* "reset" only resets in memory; persist it as a separate request
			   because the web API rejects chained ";;" commands. */
			runCmd("save settings", function () {
				setTimeout(load, 500);
			});
		}, function (err) {
			showMessage(err);
		});
	}
}

function rebootDevice() {
	if (confirm(lang("confirm_reboot"))) {
		runCmd("reboot", function () {
			showMessage("ERROR: rebooting");
		}, function (err) {
			showMessage(err);
		});
	}
}