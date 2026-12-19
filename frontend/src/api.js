import { useEffect, useState } from 'react';

// The Electron build is served from FastAPI itself, so use that same origin.
const desktopOrigin = window.location.pathname.startsWith('/ui/')
    ? window.location.origin + '/api'
    : null;

export const API_BASE = (desktopOrigin || import.meta.env.VITE_API_BASE ||
    'http://127.0.0.1:8001/api').replace(/\/$/, '');

export async function request(path, options = {}) {
    let response;
    try {
        response = await fetch(API_BASE + path, options);
    } catch (error) {
        if (error.name === 'AbortError') throw error;
        throw new Error('Unable to reach the FileGenome backend. Check that Uvicorn is running on port 8001.');
    }
    const data = await response.json().catch(() => ({}));
    if (!response.ok) {
        const detail = typeof data.detail === 'string'
            ? data.detail
            : 'Request failed (HTTP ' + response.status + ').';
        throw new Error(detail);
    }
    return data;
}

export function useResource(path, revision = 0) {
    const key = path + ':' + revision;
    const [state, setState] = useState({ key: '', data: null, error: '' });

    useEffect(() => {
        if (!path) return;
        const controller = new AbortController();
        request(path, { signal: controller.signal })
            .then(data => setState({ key, data, error: '' }))
            .catch(error => {
                if (!controller.signal.aborted) {
                    setState({ key, data: null, error: error.message });
                }
            });
        return () => controller.abort();
    }, [path, key]);

    if (!path) return { loading: false, data: null, error: '' };
    if (state.key !== key) return { loading: true, data: null, error: '' };
    return { loading: false, data: state.data, error: state.error };
}
