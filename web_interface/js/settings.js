/* This software is licensed under the MIT License: https://github.com/spacehuhntech/esp8266_deauther */

var settingsJson = {};

function load() {
	getFile("settings.json", function (res) {
		settingsJson = JSON.parse(res);
		showMessage("connected");
		draw();
	});
}

function draw() {
	var html = "";
	for (var rawKey in settingsJson) {
		var key = esc(rawKey);
		if (settingsJson.hasOwnProperty(rawKey)) {
			html += "<div class='row'>"
				+ "<div class='col-6'>"
				+ "<label class='settingName " + (typeof settingsJson[rawKey] == "boolean" ? "labelFix" : "") + "' for='" + key + "'>" + key + ":</label>"
				+ "</div>"
				+ "<div class='col-6'>";

			if (typeof settingsJson[rawKey] == "boolean") {
				html += "<label class='checkBoxContainer'><input type='checkbox' name='" + key + "' " + (settingsJson[rawKey] ? "checked" : "") + " onchange='save(\"" + key + "\",!settingsJson[\"" + key + "\"])'><span class='checkmark'></span></label>";
			} else if (typeof settingsJson[rawKey] == "number") {
				html += "<input type='number' name='" + key + "' value=" + esc(settingsJson[rawKey]) + " onchange='save(\"" + key + "\",parseInt(this.value))'>";
			} else if (typeof settingsJson[rawKey] == "string") {
				html += "<input type='text' name='" + key + "' value='" + esc(settingsJson[rawKey]) + "' " + (rawKey == "version" ? "readonly" : "") + " onchange='save(\"" + key + "\",this.value)'>";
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
	}
	getE("settingsList").innerHTML = html;
}

function save(key, value) {
	if (key) {
		settingsJson[key] = value;
		runCmd("set " + key + " \"" + value + "\"");
	} else {
		runCmd("save settings", function (res) {
			load();
		});
	}
}