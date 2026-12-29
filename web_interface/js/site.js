/* This software is licensed under the MIT License: https://github.com/spacehuhntech/esp8266_deauther */

var langJson = {};
var langFallbackTried = false;

function getE(name) {
	return document.getElementById(name);
}

function esc(str) {
	if (str) {
		return str.toString()
			.replace(/&/g, '&amp;')
			.replace(/</g, '&lt;')
			.replace(/>/g, '&gt;')
			.replace(/\"/g, '&quot;')
			.replace(/\'/g, '&#39;')
			.replace(/\//g, '&#x2F;');
	}
	return "";
}

function convertLineBreaks(str) {
	if (str) {
		str = str.toString();
		str = str.replace(/(?:\r\n|\r|\n)/g, '<br>');
		return str;
	}
	return "";
}

/* Quote an untrusted value for a CLI command. The CLI treats backslash as an
   escape character, toggles quoting on unescaped double quotes, and splits
   commands on unescaped ";;", so escape all three before embedding a value.
   This is defence-in-depth on top of the server-side command allowlist. */
function quoteArg(value) {
	return '"' + String(value === undefined || value === null ? "" : value)
		.replace(/\\/g, '\\\\')
		.replace(/"/g, '\\"')
		.replace(/;/g, '\\;')
		.replace(/[\r\n\t]/g, ' ') + '"';
}

function showMessage(msg) {
	var status = getE("status");
	if (!status) return;

	if (msg && msg.indexOf("ERROR") === 0) {
		status.style.backgroundColor = "#d33";
		status.textContent = "disconnected";

		console.error("disconnected (" + msg + ")");
	} else if (msg && msg.indexOf("LOADING") === 0) {
		status.style.backgroundColor = "#fc0";
		status.textContent = "loading...";
	} else {
		status.style.backgroundColor = "#3c5";
		status.textContent = "connected";

		console.log("" + msg + "");
	}
}

function getFile(adr, callback, timeout, method, onTimeout, onError, raw) {
	/* fallback stuff */
	if (adr === undefined) return;
	if (callback === undefined) callback = function () { };
	if (timeout === undefined) timeout = 8000;
	if (method === undefined) method = "GET";
	if (raw === undefined) raw = false;
	if (onTimeout === undefined) {
		onTimeout = function () {
			showMessage("ERROR: timeout loading file " + adr);
		};
	}
	if (onError === undefined) {
		onError = function () {
			showMessage("ERROR: loading file: " + adr);
		};
	}

	/* create request */
	var request = new XMLHttpRequest();

	/* set parameter for request */
	request.open(method, raw ? adr : encodeURI(adr), true);

	/* mark the request as same-origin XHR: blocks simple cross-site CSRF from forms/links/images */
	try {
		request.setRequestHeader("X-Requested-With", "XMLHttpRequest");
	} catch (e) { }

	request.timeout = timeout;
	request.ontimeout = onTimeout;
	request.onerror = function () {
		onError("ERROR: network error loading " + adr);
	};
	request.overrideMimeType("application/json");

	request.onreadystatechange = function () {
		if (this.readyState == 4) {
			if (this.status == 200) {
				showMessage("CONNECTED");
				callback(this.responseText);
			} else if (this.status > 0) {
				/* surface rejected/failed requests instead of leaving "loading..." forever */
				onError("ERROR: HTTP " + this.status + " for " + adr);
			}
		}
	};

	showMessage("LOADING");

	/* send request */
	request.send();

	console.log(adr);
}

function lang(key) {
	return convertLineBreaks(esc(langJson[key]));
}

/* run a CLI command over the web API with proper URL encoding */
function runCmd(cmd, callback, onError) {
	if (callback === undefined) callback = function () { };
	getFile("run?cmd=" + encodeURIComponent(cmd), callback, 8000, "GET", undefined, onError, true);
}

function applyLang() {
	var elements = document.querySelectorAll("[data-translate]");
	for (var i = 0; i < elements.length; i++) {
		var element = elements[i];
		element.innerHTML = lang(element.getAttribute("data-translate"));
	}
	var language = langJson["lang"] || "en";
	document.querySelector('html').setAttribute("lang", language);
	if (typeof load !== 'undefined') load();
}

function parseLang(fileStr) {
	var parsed = null;
	try {
		parsed = JSON.parse(fileStr);
	} catch (e) {
		console.error("Invalid language file", e);
	}

	if (!parsed || typeof parsed !== "object") {
		if (!langFallbackTried) {
			langFallbackTried = true;
			getFile("lang/en.lang", parseLang);
			return;
		}
		parsed = {};
	}
	langJson = parsed;

	var loadedLang = langJson["lang"] || "en";

	/* English is the fallback for missing keys. Merge it in for non-English
	   languages so partially translated files never leave blank labels. */
	if (loadedLang != "en") {
		getFile("lang/en.lang", function (enRes) {
			try {
				var en = JSON.parse(enRes);
				for (var key in en) {
					if (Object.prototype.hasOwnProperty.call(en, key) &&
						!Object.prototype.hasOwnProperty.call(langJson, key)) {
						langJson[key] = en[key];
					}
				}
			} catch (e) {
				console.error("Invalid English fallback language file", e);
			}
			applyLang();
		}, 2000, "GET", applyLang, applyLang);
	} else {
		applyLang();
	}
}

function loadLang() {
	var language = "default"; //navigator.language.slice(0, 2);
	getFile("lang/" + language + ".lang",
		parseLang,
		2000,
		"GET",
		function () {
			getFile("lang/en.lang", parseLang);
		}, function () {
			getFile("lang/en.lang", parseLang);
		}
	);
}

window.addEventListener('load', function () {
	var status = getE("status");
	if (status && !status.textContent) {
		status.style.backgroundColor = "#3c5";
		status.textContent = "connected";
	}
});