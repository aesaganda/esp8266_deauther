/* This software is licensed under the MIT License: https://github.com/spacehuhntech/esp8266_deauther */

var ssidJson = { "random": false, "ssids": [] };

function load() {
	runCmd("save ssids", function () {
		getFile("ssids.json", function (res) {
			try {
				ssidJson = JSON.parse(res);
			} catch (e) {
				showMessage("ERROR: invalid ssids.json");
				return;
			}
			showMessage("connected");
			draw();
		});
	});
}

function draw() {
	var html;

	html = "<tr>"
		+ "<th class='id' scope='col'>#</th>"
		+ "<th class='ssid' scope='col'>SSID</th>"
		+ "<th class='lock' scope='col'>WPA2</th>"
		+ "<th class='save' scope='col'></th>"
		+ "<th class='remove' scope='col'></th>"
		+ "</tr>";

	for (var i = 0; i < ssidJson.ssids.length; i++) {
		html += "<tr>"
			+ "<td class='id'>" + i + "</td>"
			+ "<td class='ssid' contenteditable='true' role='textbox' aria-label='SSID " + i + "' id='ssid_" + i + "'>" + esc(ssidJson.ssids[i][0].substring(0, 32)) + "</td>"
			+ "<td class='lock clickable' onclick='changeEnc(" + i + ")' id='enc_" + i + "'>" + (ssidJson.ssids[i][1] ? "&#x1f512;" : "-") + "</td>"
			+ "<td class='save'><button type='button' class='green' onclick='save(" + i + ")'>" + lang("save") + "</button></td>"
			+ "<td class='remove'><button type='button' class='red' aria-label='Remove SSID " + i + "' onclick='remove(" + i + ")'>X</button></td>"
			+ "</tr>";
	}

	getE("randomBtn").innerHTML = ssidJson.random ? lang("disable_random") : lang("enable_random");

	getE("ssidTable").innerHTML = html;
}

function remove(id) {
	ssidJson.ssids.splice(id, 1);
	runCmd("remove ssid " + id);
	draw();
}

function add() {
	var ssidStr = getE("ssid").value;
	var wpa2 = getE("enc").checked;
	var clones = parseInt(getE("ssidNum").value, 10);
	var force = getE("overwrite").checked;

	if (isNaN(clones) || clones < 1) clones = 1;

	if (ssidStr.length > 0) {
		var cmdStr = "add ssid " + quoteArg(ssidStr) + " -cl " + clones + (wpa2 ? " -wpa2" : "") + (force ? " -f" : "");

		runCmd(cmdStr);

		for (var i = 0; i < clones; i++) {
			if (ssidJson.ssids.length >= 60) ssidJson.ssids.splice(0, 1);
			ssidJson.ssids.push([ssidStr, wpa2]);
		}

		draw();
	}
}

function enableRandom() {
	if (ssidJson.random) {
		runCmd("disable random", function () {
			load();
		});
	} else {
		var interval = parseInt(getE("interval").value, 10);
		if (isNaN(interval) || interval < 1) {
			showMessage("ERROR: invalid interval");
			return;
		}
		runCmd("enable random " + interval, function () {
			load();
		});
	}
}

function addSelected() {
	runCmd("add ssid -s" + (getE("overwrite").checked ? " -f" : ""));
}

function changeEnc(id) {
	ssidJson.ssids[id][1] = !ssidJson.ssids[id][1];
	draw();
	save(id);
}

function removeAll() {
	if (!confirm(lang("confirm_remove_all"))) return;
	ssidJson.ssids = [];
	runCmd("remove ssids");
	draw();
}

function save(id) {
	var name = getE("ssid_" + id).textContent.substring(0, 32);
	var wpa2 = ssidJson.ssids[id][1];
	ssidJson.ssids[id] = [name, wpa2];

	runCmd("replace ssid " + id + " -n " + quoteArg(name) + (wpa2 ? " -wpa2" : ""));
}