function postData(filename, data) {
	//refresh_time = 2000;
	if (window.XMLHttpRequest) {
		xmlhttp_post = new XMLHttpRequest();
	} else if (window.ActiveXObject) {
		xmlhttp_post = new ActiveXObject("Microsoft.XMLHTTP");
	} else {
		throw new Error("Ajax is not supported by this browser");
	}

	// callback function
	xmlhttp_post.onreadystatechange = function () {
		if (xmlhttp_post.readyState === 4) {
			if (xmlhttp_post.status == 200 && xmlhttp_post.status < 300) {
				alert("This is strange, should not happen");
			} else if (xmlhttp_post.status == 403) {
				alert("The change is not accepted by the SatPI server (403 Forbidden)");
			}
		}
	}

	// specify our action, location and send to the server. The header is needed, the server
	// does not accept the change of a page of another site (that can not send this header).
	xmlhttp_post.open("POST", filename);
	xmlhttp_post.setRequestHeader("Content-Type", "text/xml");
	xmlhttp_post.setRequestHeader("X-Requested-With", "SatPI");
	xmlhttp_post.send(data);
}
