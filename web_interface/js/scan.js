/* This software is licensed under the MIT License: https://github.com/spacehuhntech/esp8266_deauther */

var nameJson = [];
var scanJson = { aps: [], stations: [] };

function drawScan() {
	var html;
	var selected;
	var width;
	var color;

	// Access Points
	getE("apNum").innerHTML = scanJson.aps.length;
	html = "<tr>"
		+ "<th class='id' scope='col'>#</th>"
		+ "<th class='ssid' scope='col'>SSID</th>"
		+ "<th class='name' scope='col'>Name</th>"
		+ "<th class='ch' scope='col'>Ch</th>"
		+ "<th class='rssi' scope='col'>RSSI</th>"
		+ "<th class='enc' scope='col'>Enc</th>"
		+ "<th class='lock' scope='col'></th>"
		+ "<th class='mac' scope='col'>MAC</th>"
		+ "<th class='vendor' scope='col'>Vendor</th>"
		+ "<th class='selectColumn' scope='col'></th>"
		+ "<th class='remove' scope='col'></th>"
		+ "</tr>";

	for (var i = 0; i < scanJson.aps.length; i++) {
		selected = scanJson.aps[i][scanJson.aps[i].length - 1];
		width = parseInt(scanJson.aps[i][3], 10) + 130;
		if (isNaN(width)) width = 0;
		if (width < 0) width = 0;
		if (width > 100) width = 100;

		if (width < 50) color = "meter_red";
		else if (width < 70) color = "meter_orange";
		else color = "meter_green";

		html += (selected ? "<tr class='selected'>" : "<tr>")
			+ "<td class='id'>" + i + "</td>"
			+ "<td class='ssid'>" + esc(scanJson.aps[i][0]) + "</td>"
			+ "<td class='name'>" + (scanJson.aps[i][1].length > 0 ? esc(scanJson.aps[i][1]) : "<button type='button' onclick='add(0," + i + ")'>" + lang("add") + "</button>") + "</td>"
			+ "<td class='ch'>" + esc(scanJson.aps[i][2]) + "</td>"
			+ "<td class='rssi'><div class='meter_background'> <div class='meter_forground " + color + "' style='width: " + width + "%;'><div class='meter_value'>" + esc(scanJson.aps[i][3]) + "</div></div> </div></td>"
			+ "<td class='enc'>" + esc(scanJson.aps[i][4]) + "</td>"
			+ "<td class='lock'>" + (scanJson.aps[i][4] == "-" ? "" : "&#x1f512;") + "</td>"
			+ "<td class='mac'>" + esc(scanJson.aps[i][5]) + "</td>"
			+ "<td class='vendor'>" + esc(scanJson.aps[i][6]) + "</td>"
			+ "<td class='selectColumn'><label class='checkBoxContainer'><input type='checkbox' aria-label='Select AP " + i + "' " + (selected ? "checked" : "") + " onclick='selectRow(0," + i + "," + (selected ? "false" : "true") + ")'><span class='checkmark'></span></label></td>"
			+ "<td class='remove'><button type='button' class='red' aria-label='Remove AP " + i + "' onclick='remove(0," + i + ")'>X</button></td>"
			+ "</tr>";
	}

	getE("apTable").innerHTML = html;

	// Stations
	getE("stNum").innerHTML = scanJson.stations.length;
	html = "<tr>"
		+ "<th class='id' scope='col'>#</th>"
		+ "<th class='vendor' scope='col'>Vendor</th>"
		+ "<th class='mac' scope='col'>MAC</th>"
		+ "<th class='ch' scope='col'>Ch</th>"
		+ "<th class='name' scope='col'>Name</th>"
		+ "<th class='pkts' scope='col'>Pkts</th>"
		+ "<th class='ap' scope='col'>AP</th>"
		+ "<th class='lastseen' scope='col'>Last seen</th>"
		+ "<th class='selectColumn' scope='col'></th>"
		+ "<th class='remove' scope='col'></th>"
		+ "</tr>";

	for (var i = 0; i < scanJson.stations.length; i++) {
		selected = scanJson.stations[i][scanJson.stations[i].length - 1];
		var ap = "";
		var apIndex = parseInt(scanJson.stations[i][5], 10);
		if (apIndex >= 0 && apIndex < scanJson.aps.length)
			ap = esc(scanJson.aps[apIndex][0]);

		html += (selected ? "<tr class='selected'>" : "<tr>")
			+ "<td class='id'>" + i + "</td>"
			+ "<td class='vendor'>" + esc(scanJson.stations[i][3]) + "</td>"
			+ "<td class='mac'>" + esc(scanJson.stations[i][0]) + "</td>"
			+ "<td class='ch'>" + esc(scanJson.stations[i][1]) + "</td>"
			+ "<td class='name'>" + (scanJson.stations[i][2].length > 0 ? esc(scanJson.stations[i][2]) : "<button type='button' onclick='add(1," + i + ")'>" + lang("add") + "</button>") + "</td>"
			+ "<td class='pkts'>" + esc(scanJson.stations[i][4]) + "</td>"
			+ "<td class='ap'>" + ap + "</td>"
			+ "<td class='lastseen'>" + esc(scanJson.stations[i][6]) + "</td>"
			+ "<td class='selectColumn'><label class='checkBoxContainer'><input type='checkbox' aria-label='Select station " + i + "' " + (selected ? "checked" : "") + " onclick='selectRow(1," + i + "," + (selected ? "false" : "true") + ")'><span class='checkmark'></span></label></td>"
			+ "<td class='remove'><button type='button' class='red' aria-label='Remove station " + i + "' onclick='remove(1," + i + ")'>X</button></td>"
			+ "</tr>";
	}

	getE("stTable").innerHTML = html;
}

function drawNames() {
	var html;
	var selected;

	// Names
	getE("nNum").innerHTML = nameJson.length;
	html = "<tr>"
		+ "<th class='id' scope='col'>#</th>"
		+ "<th class='mac' scope='col'>MAC</th>"
		+ "<th class='vendor' scope='col'>Vendor</th>"
		+ "<th class='name' scope='col'>Name</th>"
		+ "<th class='ap' scope='col'>AP-BSSID</th>"
		+ "<th class='ch' scope='col'>Ch</th>"
		+ "<th class='save' scope='col'></th>"
		+ "<th class='selectColumn' scope='col'></th>"
		+ "<th class='remove' scope='col'></th>"
		+ "</tr>";

	for (var i = 0; i < nameJson.length; i++) {
		selected = nameJson[i][nameJson[i].length - 1];

		html += (selected ? "<tr class='selected'>" : "<tr>")
			+ "<td class='id'>" + i + "</td>"
			+ "<td class='mac' contentEditable='true' role='textbox' aria-label='MAC " + i + "' id='name_" + i + "_mac'>" + esc(nameJson[i][0]) + "</td>"
			+ "<td class='vendor'>" + esc(nameJson[i][1]) + "</td>"
			+ "<td class='name' contentEditable='true' role='textbox' aria-label='Name " + i + "' id='name_" + i + "_name'>" + esc(nameJson[i][2].substring(0, 16)) + "</td>"
			+ "<td class='ap' contentEditable='true' role='textbox' aria-label='AP BSSID " + i + "' id='name_" + i + "_apbssid'>" + esc(nameJson[i][3]) + "</td>"
			+ "<td class='ch' contentEditable='true' role='textbox' aria-label='Channel " + i + "' id='name_" + i + "_ch'>" + esc(nameJson[i][4]) + "</td>"
			+ "<td class='save'><button type='button' class='green' onclick='save(" + i + ")'>" + lang("save") + "</button></td>"
			+ "<td class='selectColumn'><label class='checkBoxContainer'><input type='checkbox' aria-label='Select name " + i + "' " + (selected ? "checked" : "") + " onclick='selectRow(2," + i + "," + (selected ? "false" : "true") + ")'><span class='checkmark'></span></label></td>"
			+ "<td class='remove'><button type='button' class='red' aria-label='Remove name " + i + "' onclick='remove(2," + i + ")'>X</button></td>"
			+ "</tr>";
	}

	getE("nTable").innerHTML = html;
}

var duts;
var elxtime;
function scan(type) {
	var scanSeconds = parseInt(getE("scanTime").value, 10);
	if (isNaN(scanSeconds) || scanSeconds < 1) {
		showMessage("ERROR: invalid scan time");
		return;
	}
	if (scanSeconds > 3600) scanSeconds = 3600;

	getE('RButton').disabled = true;
	switch (type) {
		case 0:
			getE('scanOne').disabled = true;
			getE('scanZero').style.visibility = 'hidden';
			elxtime = 2450;
			break;
		case 1:
			getE('scanZero').disabled = true;
			getE('scanOne').style.visibility = 'hidden';
			elxtime = scanSeconds * 1000 + 1500;
			break;
	}
	var cmdStr = "scan "
		+ (type == 0 ? "aps " : "stations -t " + scanSeconds + "s")
		+ " -ch " + getE("ch").options[getE("ch").selectedIndex].value;
	runCmd(cmdStr, function () { }, function (err) {
		showMessage(err);
		buttonFunc();
	});
	duts = parseInt(type, 10);
	setTimeout(buttonFunc, elxtime);
	setTimeout(load, elxtime);
}

function buttonFunc() {
	switch (duts) {
		case 0:
			getE('scanZero').style.visibility = 'visible';
			getE('scanOne').disabled = false;
			break;
		case 1:
			getE('scanOne').style.visibility = 'visible';
			getE('scanZero').disabled = false;
	}
	getE('RButton').disabled = false;
}

function load() {
	// APs and Stations
	runCmd("save scan", function () {
		getFile("scan.json", function (res) {
			try {
				scanJson = JSON.parse(res);
				if (!scanJson.aps) scanJson.aps = [];
				if (!scanJson.stations) scanJson.stations = [];
			} catch (e) {
				showMessage("ERROR: invalid scan.json");
				return;
			}
			showMessage("connected");
			drawScan();
		});
	});
	// Names
	runCmd("save names", function () {
		getFile("names.json", function (res) {
			try {
				nameJson = JSON.parse(res);
			} catch (e) {
				showMessage("ERROR: invalid names.json");
				return;
			}
			showMessage("connected");
			drawNames();
		});
	});
}

function selectRow(type, id, selected) {
	switch (type) {
		case 0:
			scanJson.aps[id][7] = selected;
			drawScan();
			runCmd((selected ? "" : "de") + "select ap " + id);
			break;
		case 1:
			scanJson.stations[id][7] = selected;
			drawScan();
			runCmd((selected ? "" : "de") + "select station " + id);
			break;
		case 2:
			save(id);
			nameJson[id][5] = selected;
			drawNames();
			runCmd((selected ? "" : "de") + "select name " + id);
	}
}

function remove(type, id) {
	switch (type) {
		case 0:
			scanJson.aps.splice(id, 1);
			drawScan();
			runCmd("remove ap " + id);
			break;
		case 1:
			scanJson.stations.splice(id, 1);
			drawScan();
			runCmd("remove station " + id);
			break;
		case 2:
			nameJson.splice(id, 1);
			drawNames();
			runCmd("remove name " + id);
	}
}

function save(id) {
	var mac = getE("name_" + id + "_mac").textContent.trim();
	var name = getE("name_" + id + "_name").textContent.trim();
	var apbssid = getE("name_" + id + "_apbssid").textContent.trim();
	var ch = getE("name_" + id + "_ch").textContent.trim();
	var changed = mac != nameJson[id][0] || name != nameJson[id][2] || apbssid != nameJson[id][3] || ch != nameJson[id][4];
	if (changed) {
		nameJson[id][0] = mac;
		nameJson[id][2] = name;
		nameJson[id][3] = apbssid;
		nameJson[id][4] = ch;

		if (nameJson[id][0].length != 17) {
			showMessage("ERROR: MAC invalid");
			return;
		}

		runCmd("replace name " + id + " -n " + quoteArg(nameJson[id][2]) + " -m " + quoteArg(nameJson[id][0]) +
			" -ch " + quoteArg(nameJson[id][4]) + " -b " + quoteArg(nameJson[id][3]) + " " + (nameJson[id][5] ? "-s" : ""));

		drawNames();
	}
}

function add(type, id) {
	if (nameJson.length >= 25) {
		showMessage("Device Name List is full!");
		return;
	}

	switch (type) {
		case 0:
			runCmd("add name " + quoteArg(scanJson.aps[id][0]) + " -ap " + id);
			scanJson.aps[id][1] = scanJson.aps[id][0];
			nameJson.push([scanJson.aps[id][5], scanJson.aps[id][6], scanJson.aps[id][0], "", scanJson.aps[id][2], false]);
			drawScan();
			break;
		case 1:
			runCmd("add name " + quoteArg(scanJson.stations[id][0]) + " -st " + id);
			scanJson.stations[id][2] = "device_" + nameJson.length;
			nameJson.push([scanJson.stations[id][0], scanJson.stations[id][3], "device_" + nameJson.length, scanJson.aps[scanJson.stations[id][5]][5], scanJson.stations[id][1], false]);
			drawScan();
			break;
		case 2:
			runCmd("add name device_" + nameJson.length + " -m 00:00:00:00:00:00 -ch 1");
			nameJson.push(["00:00:00:00:00:00", "", "device_" + nameJson.length, "", 1, false]);
			drawNames();
	}

	drawNames();
}

function selectAll(type, select) {
	switch (type) {
		case 0:
			runCmd((select ? "" : "de") + "select aps");
			for (var i = 0; i < scanJson.aps.length; i++) scanJson.aps[i][7] = select;
			drawScan();
			break;
		case 1:
			runCmd((select ? "" : "de") + "select stations");
			for (var i = 0; i < scanJson.stations.length; i++) scanJson.stations[i][7] = select;
			drawScan();
			break;
		case 2:
			runCmd((select ? "" : "de") + "select names");
			for (var i = 0; i < nameJson.length; i++) nameJson[i][5] = select;
			drawNames();
	}
}