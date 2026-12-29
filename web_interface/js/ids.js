/* This software is licensed under the MIT License: https://github.com/spacehuhntech/esp8266_deauther */

var idsJSON = {};
var idsPollTimer = null;
var idsLogLoaded = false;

function alertKindLabel(kind) {
	switch (kind) {
		case "deauth": return lang("ids_kind_deauth");
		case "beacon": return lang("ids_kind_beacon");
		case "probe": return lang("ids_kind_probe");
		case "evil_twin": return lang("ids_kind_evil_twin");
		default: return lang("ids_kind_none");
	}
}

function formatDuration(ms) {
	if (!ms || ms < 0) return "-";
	var s = Math.floor(ms / 1000);
	if (s < 60) return s + "s";
	var m = Math.floor(s / 60);
	if (m < 60) return m + "m " + (s % 60) + "s";
	var h = Math.floor(m / 60);
	return h + "h " + (m % 60) + "m";
}

function drawIds() {
	var enabled = getE("idsEnabled");
	if (!enabled) return;

	enabled.textContent = idsJSON.enabled ? "ON" : "OFF";
	getE("idsAlerting").textContent = idsJSON.alerting ? "ALERT" : "-";
	getE("idsAlerting").className = idsJSON.alerting ? "ids-alert" : "";

	getE("idsDeauth").textContent = idsJSON.deauthRate || 0;
	getE("idsBeacon").textContent = idsJSON.beaconRate || 0;
	getE("idsProbe").textContent = idsJSON.probeRate || 0;
	getE("idsAlerts").textContent = idsJSON.alerts || 0;

	getE("idsKind").textContent = alertKindLabel(idsJSON.alertKind);
	getE("idsLastAt").textContent = idsJSON.lastAlertTime ? formatDuration(idsJSON.lastAlertTime) : "-";
	getE("idsLastAlert").textContent = idsJSON.lastAlert || lang("ids_no_alerts");

	getE("idsDeauthAlerts").textContent = idsJSON.deauthAlerts || 0;
	getE("idsBeaconAlerts").textContent = idsJSON.beaconAlerts || 0;
	getE("idsProbeAlerts").textContent = idsJSON.probeAlerts || 0;
	getE("idsEvilTwinAlerts").textContent = idsJSON.evilTwinAlerts || 0;

	getE("idsToggle").textContent = idsJSON.enabled ? "DISABLE IDS" : "ENABLE IDS";
}

function loadIds() {
	getFile("ids.json", function (response) {
		try {
			idsJSON = JSON.parse(response);
			drawIds();
		} catch (e) {
			console.error("Invalid ids.json", e);
		}
	}, 4000, "GET", function () { /* AP may be down while sniffing */ }, function () { /* ignore */ });
}

function toggleIds() {
	runCmd(idsJSON.enabled ? "ids off" : "ids on", function () {
		setTimeout(loadIds, 300);
	}, function (err) {
		showMessage(err);
	});
}

function ackIds() {
	runCmd("ids ack", function () {
		setTimeout(loadIds, 300);
	}, function (err) {
		showMessage(err);
	});
}

function clearIds() {
	if (confirm("Clear the IDS alert log and reset alert counters?")) {
		runCmd("ids clear", function () {
			setTimeout(function () {
				loadIds();
				loadIdsLog();
			}, 300);
		});
	}
}

function loadIdsLog() {
	var box = getE("idsLog");
	if (!box) return;

	box.textContent = "Loading log...";
	getFile("ids.log", function (response) {
		box.textContent = response && response.length > 0 ? response : "(no log entries)";
		idsLogLoaded = true;
	}, 4000, "GET", function () {
		box.textContent = "(log unavailable)";
	}, function (err) {
		box.textContent = "(log unavailable: " + err + ")";
	}, true);
}

function load() {
	loadIds();
	if (!idsPollTimer) {
		idsPollTimer = setInterval(loadIds, 2000);
	}
}