// Light/Dark theme support for the pages that use Bootstrap 5.
// Load this script in the <head>, so the right theme is set before the page is drawn.
(function () {
	'use strict';

	const KEY = 'satpi-theme';

	function stored() {
		try {
			return localStorage.getItem(KEY);
		} catch (e) {
			return null;
		}
	}

	function preferred() {
		const saved = stored();
		if (saved === 'dark' || saved === 'light') {
			return saved;
		}
		return window.matchMedia && window.matchMedia('(prefers-color-scheme: dark)').matches ? 'dark' : 'light';
	}

	function set(theme) {
		document.documentElement.setAttribute('data-bs-theme', theme);
		try {
			localStorage.setItem(KEY, theme);
		} catch (e) {
			// Storage not available, theme is just not remembered
		}
	}

	function get() {
		return document.documentElement.getAttribute('data-bs-theme') || 'light';
	}

	document.documentElement.setAttribute('data-bs-theme', preferred());

	window.SatPITheme = { get: get, set: set };
})();
