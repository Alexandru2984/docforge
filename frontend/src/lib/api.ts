import type { SessionPayload } from './types';

const API_BASE = '/api/v1';
let csrfToken = '';

export class ApiError extends Error {
  status: number;
  code: string;
  details?: unknown;

  constructor(status: number, code: string, message: string, details?: unknown) {
    super(message);
    this.name = 'ApiError';
    this.status = status;
    this.code = code;
    this.details = details;
  }
}

export function setCsrfToken(token: string) {
  csrfToken = token;
}

export function getCsrfToken() {
  return csrfToken;
}

function normalizeError(payload: unknown, status: number): ApiError {
  const body = payload as {
    error?: { code?: string; message?: string; details?: unknown };
  } | null;
  const code = body?.error?.code ?? 'request_failed';
  const message = body?.error?.message ?? `Request failed (${status})`;
  return new ApiError(status, code, message, body?.error?.details);
}

const SESSION_ENDED = new Set([
  'authentication_required',
  'session_expired',
  'invalid_authorization',
  'mfa_locked',
  'request_failed',
]);

export async function api<T>(
  path: string,
  options: RequestInit & { json?: unknown } = {},
): Promise<T> {
  const { json, headers, ...rest } = options;
  const requestHeaders = new Headers(headers);
  if (json !== undefined) {
    requestHeaders.set('Content-Type', 'application/json');
  }
  if (
    csrfToken &&
    (rest.method ?? 'GET').toUpperCase() !== 'GET' &&
    (rest.method ?? 'GET').toUpperCase() !== 'HEAD'
  ) {
    requestHeaders.set('X-CSRF-Token', csrfToken);
  }
  const response = await fetch(`${API_BASE}${path}`, {
    ...rest,
    headers: requestHeaders,
    credentials: 'include',
    body: json !== undefined ? JSON.stringify(json) : rest.body,
  });
  const text = await response.text();
  let payload: unknown = null;
  if (text) {
    try {
      payload = JSON.parse(text);
    } catch {
      payload = null;
    }
  }
  if (!response.ok) {
    const error = normalizeError(payload, response.status);
    // Only codes meaning the session itself is gone sign the user out. A 401
    // for a wrong confirmation password or code keeps the session intact.
    if (response.status === 401 && SESSION_ENDED.has(error.code)) {
      window.dispatchEvent(new CustomEvent('docforge:unauthorized'));
    }
    throw error;
  }
  return payload as T;
}

export interface UploadOptions {
  temporary?: boolean;
  folderId?: string;
  onProgress?: (percent: number) => void;
}

export function uploadDocuments(
  files: File[],
  options: UploadOptions = {},
): Promise<{ documents: import('./types').Doc[] }> {
  return new Promise((resolve, reject) => {
    const form = new FormData();
    for (const file of files) form.append('file', file, file.name);
    if (options.temporary) form.append('temporary', 'true');
    if (options.folderId) form.append('folder_id', options.folderId);
    const xhr = new XMLHttpRequest();
    xhr.open('POST', `${API_BASE}/documents`);
    xhr.withCredentials = true;
    if (csrfToken) xhr.setRequestHeader('X-CSRF-Token', csrfToken);
    xhr.upload.onprogress = (event) => {
      if (event.lengthComputable && options.onProgress) {
        options.onProgress(Math.round((event.loaded / event.total) * 100));
      }
    };
    xhr.onerror = () =>
      reject(new ApiError(0, 'network_error', 'Network request failed'));
    xhr.onload = () => {
      let payload: unknown = null;
      try {
        payload = xhr.responseText ? JSON.parse(xhr.responseText) : null;
      } catch {
        payload = null;
      }
      if (xhr.status >= 200 && xhr.status < 300) {
        resolve(payload as { documents: import('./types').Doc[] });
      } else {
        const error = normalizeError(payload, xhr.status);
        if (xhr.status === 401 && SESSION_ENDED.has(error.code)) {
          window.dispatchEvent(new CustomEvent('docforge:unauthorized'));
        }
        reject(error);
      }
    };
    xhr.send(form);
  });
}

export async function downloadDocument(
  documentId: string,
  filename?: string,
): Promise<void> {
  const response = await fetch(
    `${API_BASE}/documents/${encodeURIComponent(documentId)}/file`,
    { credentials: 'include' },
  );
  if (!response.ok) {
    let payload: unknown = null;
    try {
      payload = await response.json();
    } catch {
      payload = null;
    }
    const error = normalizeError(payload, response.status);
    if (response.status === 401 && SESSION_ENDED.has(error.code)) {
      window.dispatchEvent(new CustomEvent('docforge:unauthorized'));
    }
    throw error;
  }
  const blob = await response.blob();
  const url = URL.createObjectURL(blob);
  const anchor = document.createElement('a');
  anchor.href = url;
  anchor.download = filename ?? 'document';
  document.body.appendChild(anchor);
  anchor.click();
  anchor.remove();
  setTimeout(() => URL.revokeObjectURL(url), 30_000);
}

export async function downloadJobOutput(
  jobId: string,
  filename?: string,
): Promise<void> {
  const response = await fetch(
    `${API_BASE}/jobs/${encodeURIComponent(jobId)}/download`,
    { credentials: 'include' },
  );
  if (!response.ok) {
    let payload: unknown = null;
    try {
      payload = await response.json();
    } catch {
      payload = null;
    }
    const error = normalizeError(payload, response.status);
    if (response.status === 401 && SESSION_ENDED.has(error.code)) {
      window.dispatchEvent(new CustomEvent('docforge:unauthorized'));
    }
    throw error;
  }
  const blob = await response.blob();
  const url = URL.createObjectURL(blob);
  const anchor = document.createElement('a');
  anchor.href = url;
  anchor.download = filename ?? 'docforge-result';
  document.body.appendChild(anchor);
  anchor.click();
  anchor.remove();
  setTimeout(() => URL.revokeObjectURL(url), 30_000);
}

export async function fetchBlob(path: string): Promise<Blob> {
  const response = await fetch(`${API_BASE}${path}`, {
    credentials: 'include',
  });
  if (!response.ok) {
    let payload: unknown = null;
    try {
      payload = await response.json();
    } catch {
      payload = null;
    }
    throw normalizeError(payload, response.status);
  }
  return response.blob();
}

export type { SessionPayload };

export async function downloadDocuments(ids: string[], filename = 'documents.zip') {
  const response = await fetch(`${API_BASE}/documents/bulk-download`, {
    method: 'POST',
    headers: {
      'Content-Type': 'application/json',
      'X-CSRF-Token': csrfToken,
    },
    credentials: 'include',
    body: JSON.stringify({ ids }),
  });
  if (!response.ok) {
    const text = await response.text();
    let payload: unknown = null;
    try {
      payload = text ? JSON.parse(text) : null;
    } catch {
      payload = null;
    }
    throw normalizeError(payload, response.status);
  }
  const blob = await response.blob();
  const url = URL.createObjectURL(blob);
  const link = document.createElement('a');
  link.href = url;
  link.download = filename;
  document.body.appendChild(link);
  link.click();
  link.remove();
  setTimeout(() => URL.revokeObjectURL(url), 30_000);
}
