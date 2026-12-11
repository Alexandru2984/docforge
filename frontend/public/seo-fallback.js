// Remove build-time public content as soon as the JavaScript application starts.
(function () {
  var node = document.getElementById('seo-fallback');
  if (node) node.remove();
})();
