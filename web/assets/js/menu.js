// Shared navigation bar. The markup works with Bootstrap 4 (data-toggle) and with
// Bootstrap 5 (data-bs-toggle), only the attributes of the used version are read.
function buildmenu() {
	var menu = "";
	menu += "<nav class=\"navbar navbar-expand-lg bg-dark navbar-dark fixed-top px-3\" data-bs-theme=\"dark\">";
	menu +=   "<a class=\"navbar-brand\" href=\"https://github.com/Barracuda09/SATPI\">SatPI</a>";
	menu +=   "<button class=\"navbar-toggler\" type=\"button\" data-toggle=\"collapse\" data-target=\"#SatPINavbar\" data-bs-toggle=\"collapse\" data-bs-target=\"#SatPINavbar\" aria-controls=\"SatPINavbar\" aria-expanded=\"false\" aria-label=\"Toggle navigation\">";
	menu +=     "<span class=\"navbar-toggler-icon\"></span>";
	menu +=   "</button>";
	menu +=   "<div class=\"collapse navbar-collapse\" id=\"SatPINavbar\">";
	menu +=     "<ul class=\"navbar-nav mr-auto me-auto\">";
	menu +=       "<li class=\"nav-item\" id=\"index\"            ><a class=\"nav-link\" href=\"index.html\"><span class=\"fas fa-home\"></span> Home</a></li>";
	menu +=       "<li class=\"nav-item\" id=\"log\"              ><a class=\"nav-link\" href=\"log.html\"><span class=\"fas fa-list-alt\"></span> Log</a></li>";
	menu +=       "<li class=\"nav-item\" id=\"frontendoverview\" ><a class=\"nav-link\" href=\"frontendoverview.html\"><span class=\"fas fa-binoculars\"></span> Frontend Overview</a></li>";
	menu +=       "<li class=\"nav-item\" id=\"frontend\"         ><a class=\"nav-link\" href=\"frontend.html\"><span class=\"fas fa-stream\"></span> Frontend</a></li>";
	menu +=       "<li class=\"nav-item\" id=\"tables\"           ><a class=\"nav-link\" href=\"tables.html\"><span class=\"fas fa-table\"></span> Tables</a></li>";
	menu +=       "<li class=\"nav-item\" id=\"config\"           ><a class=\"nav-link\" href=\"config.html\"><span class=\"fas fa-cogs\"></span> Configure</a></li>";
	menu +=       "<li class=\"nav-item\" id=\"wiki\"             ><a class=\"nav-link\" href=\"https://github.com/Barracuda09/SATPI/wiki\"><span class=\"fas fa-question\"></span> Wiki</a></li>";
	menu +=       "<li class=\"nav-item\" id=\"contact\"          ><a class=\"nav-link\" href=\"contact.html\"><span class=\"fas fa-envelope-open\"></span> Contact</a></li>";
	menu +=       "<li class=\"nav-item\" id=\"about\"            ><a class=\"nav-link\" href=\"about.html\"><span class=\"fas fa-info-circle\"></span> About</a></li>";
	menu +=     "</ul>";
	menu +=     "<span class=\"navbar-text small-text-size\" id=\"Copyright\"></span>";
	// Only shown on pages that support the light/dark theme (see initThemeToggle)
	menu +=     "<button type=\"button\" class=\"btn btn-sm btn-outline-light ml-2 ms-2 d-none\" id=\"themeToggle\" title=\"Switch light/dark theme\" aria-label=\"Switch light/dark theme\"><span class=\"fas fa-moon\"></span></button>";
	menu +=   "</div>";
	menu += "</nav>";
	return menu;
}

function initThemeToggle() {
	var button = document.getElementById("themeToggle");
	// Only available on pages that load theme.js (Bootstrap 5)
	if (!button || !window.SatPITheme) {
		return;
	}
	var icon = button.firstChild;
	var update = function() {
		icon.className = (window.SatPITheme.get() === "dark") ? "fas fa-sun" : "fas fa-moon";
	};
	button.classList.remove("d-none");
	button.addEventListener("click", function() {
		window.SatPITheme.set(window.SatPITheme.get() === "dark" ? "light" : "dark");
		update();
	});
	update();
}

function setMenuItemActive(param) {
	var obj = document.getElementById(param);
	document.getElementById("Copyright").appendChild(document.createTextNode("Copyright \xA9 2014 -" + (new Date().getFullYear()) + " Marc Postema"))
	obj.classList.add("active");
	var link = obj.querySelector(".nav-link");
	if (link) {
		link.classList.add("active");
		link.setAttribute("aria-current", "page");
	}
	initThemeToggle();
}
