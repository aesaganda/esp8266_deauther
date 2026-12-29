/* This software is licensed under the MIT License: https://github.com/spacehuhntech/esp8266_deauther */

var attackJSON = [[false, 0, 0], [false, 0, 0], [false, 0, 0]];
var idsJSON = {};
var idsPollStarted = false;

function drawIds() {
	var e = getE("idsEnabled");
	if (!e) return;
	e.innerHTML = idsJSON.enabled ? "ON" : "OFF";
	getE("idsAlerting").innerHTML = idsJSON.alerting ? "ALERT" : "-";
	getE("idsDeauth").innerHTML = esc((idsJSON.deauthRate || 0) + "");
	getE("idsBeacon").innerHTML = esc((idsJSON.beaconRate || 0) + "");
	getE("idsProbe").innerHTML = esc((idsJSON.probeRate || 0) + "");
	getE("idsAlerts").innerHTML = esc((idsJSON.alerts || 0) + "");
	getE("idsLastAlert").innerHTML = idsJSON.lastAlert ? esc(idsJSON.lastAlert) : "";
}

function loadIds() {
	getFile("ids.json", function (response) {
		try {
			idsJSON = JSON.parse(response);
			drawIds();
		} catch (e) {
			console.error("Invalid ids.json");
		}
	}, 4000, "GET", function () { /* AP may be down while sniffing */ }, function () { /* ignore */ });
}

function toggleIds() {
	runCmd(idsJSON.enabled ? "ids off" : "ids on", function () {
		setTimeout(loadIds, 300);
	});
}

function clearIds() {
	if (confirm("Clear IDS log?")) {
		runCmd("ids clear", function () {
			setTimeout(loadIds, 300);
		});
	}
}

function draw() {
	getE("deauth").innerHTML = attackJSON[0][0] ? lang("stop") : lang("start");
	getE("beacon").innerHTML = attackJSON[1][0] ? lang("stop") : lang("start");
	getE("probe").innerHTML = attackJSON[2][0] ? lang("stop") : lang("start");

	getE("deauthTargets").innerHTML = esc(attackJSON[0][1] + "");
	getE("beaconTargets").innerHTML = esc(attackJSON[1][1] + "");
	getE("probeTargets").innerHTML = esc(attackJSON[2][1] + "");

	getE("deauthPkts").innerHTML = esc(attackJSON[0][2] + "/" + attackJSON[0][3]);
	getE("beaconPkts").innerHTML = esc(attackJSON[1][2] + "/" + attackJSON[1][3]);
	getE("probePkts").innerHTML = esc(attackJSON[2][2] + "/" + attackJSON[2][3]);

	getE("allpkts").innerHTML = esc(attackJSON[3] + "");
}

function stopAll() {
	getFile("run?cmd=stop attack", function () {
		load();
	});
}

function start(mode) {
	switch (mode) {
		case 0:
			attackJSON[0][0] = !attackJSON[0][0];
			break;
		case 1:
			attackJSON[1][0] = !attackJSON[1][0];
			break;
		case 2:
			attackJSON[2][0] = !attackJSON[2][0];
			break;
	}
	getFile("run?cmd=attack" + (attackJSON[0][0] ? " -d" : "") + (attackJSON[1][0] ? " -b" : "") + (attackJSON[2][0] ? " -p" : ""), function () {
		setTimeout(load, 2000);
		draw();
	});
}

function load() {
	getFile("attack.json", function (response) {
		attackJSON = JSON.parse(response);
		console.log(response);
		showMessage("connected");
		draw();
	});
	loadIds();
	if (!idsPollStarted) {
		idsPollStarted = true;
		setInterval(loadIds, 5000);
	}
}