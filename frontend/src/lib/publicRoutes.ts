export function localizedPublicPath(path: string, language: 'en' | 'ro') {
  return language === 'ro' ? (path === '/' ? '/ro' : `/ro${path}`) : path;
}

export function publicRoute(pathname: string) {
  const path = pathname.replace(/\/$/, '') || '/';
  const romanian = path === '/ro' || path.startsWith('/ro/');
  const englishPath = romanian ? path.slice(3) || '/' : path;
  return /^\/(?:tools(?:\/[^/]+)?|help|privacy)?$/.test(englishPath)
    ? { englishPath, language: romanian ? 'ro' as const : 'en' as const }
    : null;
}
