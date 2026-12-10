import { useCallback, useEffect, useRef, useState } from 'react';
import { api } from '@/lib/api';
import type { Job } from '@/lib/types';

export function useAsync<T>(
  loader: () => Promise<T>,
  deps: unknown[],
): {
  data: T | undefined;
  loading: boolean;
  error: unknown;
  reload: () => void;
  setData: (value: T) => void;
} {
  const [data, setData] = useState<T>();
  const [loading, setLoading] = useState(true);
  const [error, setError] = useState<unknown>(null);
  const [nonce, setNonce] = useState(0);
  const mounted = useRef(true);

  useEffect(() => {
    mounted.current = true;
    return () => {
      mounted.current = false;
    };
  }, []);

  useEffect(() => {
    let active = true;
    setLoading(true);
    setError(null);
    loader()
      .then((value) => {
        if (active && mounted.current) setData(value);
      })
      .catch((reason) => {
        if (active && mounted.current) setError(reason);
      })
      .finally(() => {
        if (active && mounted.current) setLoading(false);
      });
    return () => {
      active = false;
    };
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [...deps, nonce]);

  const reload = useCallback(() => setNonce((value) => value + 1), []);
  return { data, loading, error, reload, setData };
}

export function usePageMeta(options: {
  title: string;
  description?: string;
  noindex?: boolean;
}) {
  const { title, description, noindex } = options;
  useEffect(() => {
    const previousTitle = document.title;
    document.title = title;
    let descriptionTag = document.querySelector<HTMLMetaElement>(
      'meta[name="description"]',
    );
    const previousDescription = descriptionTag?.content;
    if (description && descriptionTag) descriptionTag.content = description;
    let robots = document.querySelector<HTMLMetaElement>(
      'meta[name="robots"]',
    );
    if (noindex) {
      if (!robots) {
        robots = document.createElement('meta');
        robots.name = 'robots';
        document.head.appendChild(robots);
      }
      robots.content = 'noindex, nofollow';
    } else if (robots) {
      robots.remove();
    }
    return () => {
      document.title = previousTitle;
      if (descriptionTag && previousDescription !== undefined) {
        descriptionTag.content = previousDescription;
      }
    };
  }, [title, description, noindex]);
}

export function useJobPolling(jobId: string | null) {
  const [job, setJob] = useState<Job | null>(null);
  const [error, setError] = useState<unknown>(null);
  const [nonce, setNonce] = useState(0);

  useEffect(() => {
    if (!jobId) return;
    let active = true;
    let timer = 0;
    const load = async () => {
      try {
        const response = await api<{ job: Job }>(`/jobs/${jobId}`);
        if (!active) return;
        setJob(response.job);
        setError(null);
        if (['queued', 'running'].includes(response.job.status)) {
          timer = window.setTimeout(load, 1200);
        }
      } catch (reason) {
        if (!active) return;
        setError(reason);
      }
    };
    void load();
    return () => {
      active = false;
      window.clearTimeout(timer);
    };
  }, [jobId, nonce]);

  return { job, error, reload: () => setNonce((value) => value + 1) };
}

export function useMediaQuery(query: string): boolean {
  const [matches, setMatches] = useState(() => window.matchMedia(query).matches);
  useEffect(() => {
    const media = window.matchMedia(query);
    const listener = () => setMatches(media.matches);
    media.addEventListener('change', listener);
    listener();
    return () => media.removeEventListener('change', listener);
  }, [query]);
  return matches;
}
