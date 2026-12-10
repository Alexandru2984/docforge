(function () {
  try {
    var saved = localStorage.getItem('docforge-theme') || 'system';
    var dark =
      saved === 'dark' ||
      (saved === 'system' &&
        window.matchMedia('(prefers-color-scheme: dark)').matches);
    document.documentElement.classList.toggle('dark', dark);
    document.documentElement.dataset.theme = saved;
  } catch (e) {}
})();
