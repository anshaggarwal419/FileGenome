import React, { useEffect, useState } from 'react';
import {
    Activity, ArrowDownRight, ArrowRight, CheckCircle2, ChevronDown,
    ChevronLeft, ChevronRight, Copy, Database, Files, FolderOpen,
    HardDrive, History, Images, LayoutDashboard, Loader2, Network,
    RefreshCw, Search, ShieldCheck, AlertCircle, FileText
} from 'lucide-react';
import { API_BASE, request, useResource } from './api.js';
import './App.css';

const NAV = [
    { id: 'overview', label: 'Overview', icon: LayoutDashboard },
    { id: 'files', label: 'File explorer', icon: Search },
    { id: 'duplicates', label: 'Duplicates', icon: Copy },
    { id: 'images', label: 'Similar images', icon: Images },
    { id: 'graph', label: 'Relationships', icon: Network },
    { id: 'history', label: 'Scan history', icon: History }
];

const COLORS = ['#367bf5', '#12a698', '#9268dd', '#e3a52b',
    '#e27d87', '#55a7cc', '#7e8a9d', '#90a84f'];

function sizeText(value) {
    let bytes = Number(value || 0);
    const units = ['B', 'KiB', 'MiB', 'GiB', 'TiB', 'PiB'];
    let i = 0;
    while (bytes >= 1024 && i < units.length - 1) {
        bytes /= 1024;
        i++;
    }
    return bytes.toLocaleString(undefined, {
        maximumFractionDigits: i ? 2 : 0
    }) + ' ' + units[i];
}

function numberText(value) {
    return Number(value || 0).toLocaleString();
}

function dateText(value) {
    if (!value) return '—';
    const normalized = String(value).includes('T') ? value
        : String(value).replace(' ', 'T') + 'Z';
    const date = new Date(normalized);
    return Number.isNaN(date.getTime()) ? String(value) : date.toLocaleString();
}

function Notice({ children, error = false }) {
    return <div className={'notice ' + (error ? 'notice-error' : '')}
        role={error ? 'alert' : 'status'}>
        {error ? <AlertCircle size={18} /> : <Activity size={18} />}
        <span>{children}</span>
    </div>;
}

function Resource({ resource, children }) {
    if (resource.loading) return <Notice>Loading scan data…</Notice>;
    if (resource.error) return <Notice error>{resource.error}</Notice>;
    return children;
}

function Panel({ title, subtitle, action, children, className = '' }) {
    return <section className={'panel ' + className}>
        <header className="panel-heading">
            <div><h2>{title}</h2>{subtitle && <p>{subtitle}</p>}</div>
            {action}
        </header>
        {children}
    </section>;
}

function Empty({ title, text }) {
    return <div className="empty-state">
        <span className="empty-icon"><FolderOpen size={28} /></span>
        <h3>{title}</h3><p>{text}</p>
    </div>;
}

function Metric({ icon: Icon, label, value, detail, accent = '' }) {
    return <div className="metric">
        <div className="metric-top">
            <span className={'metric-icon ' + accent}><Icon size={20} /></span>
            <span className="metric-label">{label}</span>
        </div>
        <strong className="metric-value">{value}</strong>
        <span className="metric-detail">{detail}</span>
    </div>;
}

function CategoryChart({ categories }) {
    const total = categories.reduce((sum, item) => sum + Number(item.total_bytes || 0), 0);
    let position = 0;
    const stops = categories.map((item, index) => {
        const start = position;
        position += total ? Number(item.total_bytes || 0) / total * 100 : 0;
        return COLORS[index % COLORS.length] + ' ' + start + '% ' + position + '%';
    });
    const background = total && stops.length
        ? 'conic-gradient(' + stops.join(', ') + ')' : '#e7edf5';
    return <div className="category-layout">
        <div className="donut" style={{ background }} role="img"
            aria-label={'Storage distribution, total ' + sizeText(total)}>
            <div className="donut-center">
                <span>Scanned storage</span>
                <strong>{sizeText(total)}</strong>
            </div>
        </div>
        <div className="category-list">
            {categories.length === 0 && <p className="muted">No categories in this scan.</p>}
            {categories.map((item, index) => {
                const share = total ? Number(item.total_bytes || 0) / total * 100 : 0;
                return <div className="category-row" key={item.category}>
                    <div className="category-name"><i style={{ background: COLORS[index % COLORS.length] }} />
                        <strong>{item.category}</strong><span>{numberText(item.file_count)} files</span></div>
                    <div className="category-amount"><strong>{sizeText(item.total_bytes)}</strong><span>{share.toFixed(1)}%</span></div>
                </div>;
            })}
        </div>
    </div>;
}

function FilesTable({ files, extra = false }) {
    if (!files.length) return <Empty title="No matching files" text="Try a different search or scan another folder." />;
    return <div className="table-wrap"><table>
        <thead><tr><th>File name / path</th><th>Category</th><th className="numeric">Size</th>
            {extra && <th>Duplicate group</th>}</tr></thead>
        <tbody>{files.map((file, index) => <tr key={(file.file_index ?? file.path) + ':' + index}>
            <td><div className="file-cell"><span className="file-symbol"><FileText size={18} /></span>
                <div><strong>{file.name}</strong><small title={file.path}>{file.path}</small></div></div></td>
            <td><span className="category-pill">{file.category || '—'}</span></td>
            <td className="numeric nowrap">{sizeText(file.size_bytes)}</td>
            {extra && <td>{file.duplicate_group ?? '—'}</td>}
        </tr>)}</tbody>
    </table></div>;
}

function Overview({ summary, onNavigate }) {
    const scan = summary.scan;
    const timings = [
        ['File scanning', scan.scan_seconds],
        ['Exact duplicates', scan.duplicate_seconds],
        ['Image analysis', scan.image_seconds],
        ['Relationship graph', scan.graph_seconds]
    ];
    const maxTime = Math.max(0.001, ...timings.map(([, v]) => Number(v || 0)));
    return <>
        <div className="metrics">
            <Metric icon={HardDrive} label="Scanned storage" value={sizeText(scan.total_bytes)}
                detail="Total size of scanned files" />
            <Metric icon={Files} label="Files indexed" value={numberText(scan.file_count)}
                detail={numberText(scan.family_count) + ' related file families'} accent="violet" />
            <Metric icon={ArrowDownRight} label="Potential savings" value={sizeText(scan.redundant_bytes)}
                detail={numberText(scan.duplicate_groups) + ' exact duplicate groups'} accent="green" />
            <Metric icon={Images} label="Similar images" value={numberText(scan.similar_pairs)}
                detail="Perceptual similarity pairs" accent="amber" />
        </div>
        <div className="dashboard-grid">
            <Panel title="Storage breakdown" subtitle="File categories in the selected scan">
                <CategoryChart categories={summary.categories || []} />
            </Panel>
            <Panel title="Engine performance" subtitle="Recorded analysis times">
                <div className="performance">
                    {timings.map(([label, value]) => <div key={label} className="timing-row">
                        <div><span>{label}</span><strong>{Number(value || 0).toFixed(2)} s</strong></div>
                        <div className="track"><div style={{ width: (Number(value || 0) / maxTime * 100) + '%' }} /></div>
                    </div>)}
                </div>
                <div className="engine-note"><ShieldCheck size={18} /><span>Exact duplicate results are verified byte by byte. Estimated savings are not automatic deletions.</span></div>
            </Panel>
        </div>
        <Panel title="Largest files" subtitle="Top 10 files by storage size"
            action={<button className="button secondary small" onClick={() => onNavigate('files')}>Explore files <ArrowRight size={15} /></button>}>
            <FilesTable files={summary.largest_files || []} />
        </Panel>
    </>;
}

function Explorer({ id, categories, revision }) {
    const [form, setForm] = useState({ keyword: '', category: '', min_mib: '0' });
    const [query, setQuery] = useState({ keyword: '', category: '', min_mib: '0' });
    const params = new URLSearchParams({ ...query, limit: '200' });
    const result = useResource('/scans/' + id + '/files?' + params.toString(), revision);
    function change(event) { setForm(prev => ({ ...prev, [event.target.name]: event.target.value })); }
    return <Panel title="Find files" subtitle="Search indexed metadata without scanning the folder again.">
        <form className="filters" onSubmit={event => { event.preventDefault(); setQuery({ ...form }); }}>
            <label className="grow"><span>File name</span><div className="input-icon"><Search size={17} />
                <input name="keyword" value={form.keyword} onChange={change} placeholder="Search by file name…" /></div></label>
            <label><span>Category</span><select name="category" value={form.category} onChange={change}>
                <option value="">All categories</option>
                {categories.map(category => <option key={category.category}>{category.category}</option>)}
            </select></label>
            <label><span>Minimum size (MiB)</span><input name="min_mib" type="number" min="0" max="1000000000"
                step="1" required value={form.min_mib} onChange={change} /></label>
            <button className="button primary" type="submit"><Search size={17} /> Search</button>
            <button className="button secondary" type="button" onClick={() => {
                const reset = { keyword: '', category: '', min_mib: '0' }; setForm(reset); setQuery(reset);
            }}>Clear</button>
        </form>
        <Resource resource={result}>
            <div className="result-summary">{numberText(result.data?.count)} results returned
                {result.data?.count >= 200 && ' · Showing up to 200 results; narrow your search for more specific files.'}</div>
            <FilesTable files={result.data?.files || []} extra />
        </Resource>
    </Panel>;
}

function DuplicateMembers({ id, group, revision }) {
    const [offset, setOffset] = useState(0);
    const members = useResource('/scans/' + id + '/duplicates/' + group.group_id
        + '?limit=100&offset=' + offset, revision);
    return <div className="group-detail">
        <Resource resource={members}>
            <div className="member-list">
                {(members.data?.files || []).map(file => <div key={file.file_index} className="member">
                    <FileText size={18} /><div><strong>{file.name}</strong><small>{file.path}</small></div>
                    <span>{sizeText(file.size_bytes)}</span>
                </div>)}
            </div>
            <div className="pagination">
                <button className="button secondary small" disabled={offset === 0} onClick={() => setOffset(v => Math.max(0, v - 100))}><ChevronLeft size={16} /> Previous</button>
                <span>{offset + 1}–{Math.min(offset + 100, group.file_count)} of {group.file_count}</span>
                <button className="button secondary small" disabled={offset + 100 >= group.file_count}
                    onClick={() => setOffset(v => v + 100)}>Next <ChevronRight size={16} /></button>
            </div>
        </Resource>
    </div>;
}

function Duplicates({ id, revision }) {
    const [open, setOpen] = useState(null);
    const result = useResource('/scans/' + id + '/duplicates?limit=200', revision);
    const groups = result.data?.groups || [];
    return <Panel title="Exact duplicate groups" subtitle="Identical files confirmed by the C++ engine.">
        <div className="info-strip"><ShieldCheck size={19} /> FileGenome is read-only. Review the paths before deciding what to remove outside the app.</div>
        <Resource resource={result}>
            {groups.length === 0 ? <Empty title="No exact duplicates found" text="There are no verified duplicate groups in this scan." />
                : <><p className="result-summary">{groups.length} groups shown · Largest potential savings first</p><div className="group-list">
                    {groups.map(group => <article className="duplicate-group" key={group.group_id}>
                        <button type="button" className="group-button" aria-expanded={open === group.group_id}
                            onClick={() => setOpen(open === group.group_id ? null : group.group_id)}>
                            <span className="metric-icon violet"><Copy size={19} /></span>
                            <span className="group-heading"><strong>Group {group.group_id}</strong><small>{group.file_count} identical files · {sizeText(group.file_size)} each</small></span>
                            <span className="saving"><small>Potential savings</small><strong>{sizeText(group.redundant_bytes)}</strong></span>
                            <ChevronDown className={open === group.group_id ? 'expanded' : ''} size={18} />
                        </button>
                        {open === group.group_id && <DuplicateMembers key={group.group_id} id={id} group={group} revision={revision} />}
                    </article>)}
                </div></>}
        </Resource>
    </Panel>;
}

function EdgeTable({ edges }) {
    if (!edges.length) return <Empty title="No relationships on this page" text="Try another filter, or scan a folder containing related files." />;
    return <div className="table-wrap"><table>
        <thead><tr><th>Source file</th><th>Related file</th><th>Relationship</th><th>Hamming distance</th></tr></thead>
        <tbody>{edges.map(edge => <tr key={edge.source_index + ':' + edge.target_index + ':' + edge.relationship_type}>
            <td><strong>{edge.source_name}</strong><small className="path-text" title={edge.source_path}>{edge.source_path}</small></td>
            <td><strong>{edge.target_name}</strong><small className="path-text" title={edge.target_path}>{edge.target_path}</small></td>
            <td><span className={'category-pill ' + (edge.relationship_type === 'similar_image' ? 'image-pill' : 'duplicate-pill')}>
                {edge.relationship_type === 'similar_image' ? 'Similar image' : 'Exact duplicate'}
            </span></td>
            <td>{edge.distance ?? '—'}</td>
        </tr>)}</tbody>
    </table></div>;
}

function NeighbourGraph({ edges }) {
    const nodes = new Map();
    for (const edge of edges) {
        nodes.set(edge.source_index, edge.source_name);
        nodes.set(edge.target_index, edge.target_name);
    }
    const [chosen, setChosen] = useState('');
    const selected = nodes.has(Number(chosen)) && chosen !== ''
        ? Number(chosen) : nodes.keys().next().value;
    if (selected === undefined) return null;

    const neighbors = new Map();
    edges.forEach(edge => {
        if (edge.source_index !== selected && edge.target_index !== selected) return;
        const other = edge.source_index === selected ? edge.target_index : edge.source_index;
        if (!neighbors.has(other)) neighbors.set(other, new Set());
        neighbors.get(other).add(edge.relationship_type);
    });
    const visible = [...neighbors.entries()].slice(0, 8);
    const height = Math.max(240, visible.length * 57 + 24);
    const middle = height / 2;
    const clip = value => value.length > 31 ? value.slice(0, 28) + '…' : value;
    return <div className="graph-area">
        <label className="graph-select"><span>Focus file</span>
            <select value={selected} onChange={event => setChosen(event.target.value)}>
                {[...nodes].map(([node, name]) => <option key={node} value={node}>{name} (#{node})</option>)}
            </select>
        </label>
        <div className="graph-legend"><span><i className="dot blue" /> Exact duplicate</span>
            <span><i className="dot purple" /> Similar image</span><span><i className="dot green-dot" /> Both</span></div>
        <svg viewBox={'0 0 760 ' + height} aria-label={'Relationships for ' + nodes.get(selected)} role="img" className="network-svg">
            {visible.map(([node, types], index) => {
                const targetY = visible.length === 1 ? middle : 36 + index * (height - 72) / (visible.length - 1);
                const color = types.size > 1 ? '#119b83' : types.has('exact_duplicate') ? '#367bf5' : '#9268dd';
                return <g key={node}>
                    <path d={'M 255 ' + middle + ' C 360 ' + middle + ' 360 ' + targetY + ' 472 ' + targetY}
                        fill="none" stroke={color} strokeWidth="2.5" opacity=".75" />
                    <circle cx="472" cy={targetY} r="4.5" fill={color} />
                    <rect x="480" y={targetY - 21} width="258" height="42" rx="9" fill="#ffffff" stroke={color} />
                    <text x="492" y={targetY + 4} fill="#17263b" fontSize="12">{clip(nodes.get(node) || 'File ' + node)}</text>
                    <title>{nodes.get(node)}</title>
                </g>;
            })}
            <rect x="18" y={middle - 27} width="240" height="54" rx="11" fill="#14243a" />
            <text x="32" y={middle + 5} fill="#ffffff" fontSize="13" fontWeight="600">{clip(nodes.get(selected))}</text>
        </svg>
        <p className="muted">{visible.length} of {neighbors.size} connections shown for this file on the current page. Other edges may be on later pages.</p>
    </div>;
}

function Relationships({ id, revision, imagesOnly = false }) {
    const [kind, setKind] = useState('');
    const [offset, setOffset] = useState(0);
    const actualKind = imagesOnly ? 'similar_image' : kind;
    const params = new URLSearchParams({ limit: '100', offset: String(offset) });
    if (actualKind) params.set('kind', actualKind);
    const result = useResource('/scans/' + id + '/relationships?' + params.toString(), revision);
    const edges = result.data?.edges || [];
    return <Panel title={imagesOnly ? 'Similar image pairs' : 'File relationships'}
        subtitle={imagesOnly ? 'Image similarity detected with perceptual hashes and Hamming distance.'
            : 'Explore the duplicate and similarity edges in the file graph.'}>
        {!imagesOnly && <div className="filters graph-filters"><label><span>Relationship type</span>
            <select value={kind} onChange={event => { setKind(event.target.value); setOffset(0); }}>
                <option value="">All relationships</option><option value="exact_duplicate">Exact duplicates</option>
                <option value="similar_image">Similar images</option>
            </select></label></div>}
        <Resource resource={result}>
            {!imagesOnly && edges.length > 0 && <NeighbourGraph edges={edges} />}
            {imagesOnly && <p className="result-summary">Lower Hamming distance means more similar perceptual fingerprints. Image content is not served by the current API.</p>}
            <EdgeTable edges={edges} />
            <div className="pagination">
                <button className="button secondary small" disabled={offset === 0}
                    onClick={() => setOffset(previous => Math.max(0, previous - 100))}><ChevronLeft size={16} /> Previous</button>
                <span>{edges.length ? offset + 1 : offset}–{offset + edges.length} edges</span>
                <button className="button secondary small" disabled={edges.length < 100}
                    onClick={() => setOffset(previous => previous + 100)}>Next <ChevronRight size={16} /></button>
            </div>
        </Resource>
    </Panel>;
}

function ScanHistory({ scans, selected, onOpen }) {
    if (!scans.length) return <Empty title="No scans yet" text="Scan a folder to create your first snapshot." />;
    return <Panel title="Previous scans" subtitle="Select a saved snapshot to inspect its results.">
        <div className="table-wrap"><table>
            <thead><tr><th>Scan</th><th>Folder</th><th>Date</th><th>Files</th><th>Storage</th><th>Action</th></tr></thead>
            <tbody>{scans.map(scan => <tr key={scan.id}>
                <td>#{scan.id} {String(scan.id) === selected && <span className="category-pill">Selected</span>}</td>
                <td><strong className="path-text" title={scan.root_path}>{scan.root_path}</strong></td>
                <td className="nowrap">{dateText(scan.scanned_at)}</td><td>{numberText(scan.file_count)}</td><td className="nowrap">{sizeText(scan.total_bytes)}</td>
                <td><button className="button secondary small" onClick={() => onOpen(scan.id)}>Open <ArrowRight size={14} /></button></td>
            </tr>)}</tbody>
        </table></div>
    </Panel>;
}

export default function App() {
    const [page, setPage] = useState('overview');
    const [revision, setRevision] = useState(0);
    const [selected, setSelected] = useState('');
    const [folder, setFolder] = useState('');
    const [scanning, setScanning] = useState(false);
    const [choosing, setChoosing] = useState(false);
    const isDesktop = typeof window.filegenome?.chooseFolder === 'function';
    const [scanError, setScanError] = useState('');
    const [scanMessage, setScanMessage] = useState('');

    const health = useResource('/health', revision);
    const history = useResource('/scans?limit=50', revision);
    const scans = history.data?.scans || [];

    useEffect(() => {
        if (!history.data) return;
        if (!scans.some(scan => String(scan.id) === selected)) {
            setSelected(scans.length ? String(scans[0].id) : '');
        }
    }, [history.data, selected, scans]);

    const summary = useResource(selected ? '/scans/' + selected + '/summary' : null, revision);
    const activeScan = summary.data?.scan;
    const title = NAV.find(item => item.id === page)?.label || 'Overview';
    const online = health.data?.status === 'running';

    function refresh() { setRevision(previous => previous + 1); }
    function openScan(id) { setSelected(String(id)); setPage('overview'); }

    async function browseFolder() {
        if (!isDesktop || scanning || choosing) return;
        setChoosing(true);
        setScanError('');
        try {
            const selectedFolder = await window.filegenome.chooseFolder();
            if (typeof selectedFolder === 'string' && selectedFolder) {
                setFolder(selectedFolder);
            }
        } catch (error) {
            setScanError('Unable to select folder: ' + error.message);
        } finally {
            setChoosing(false);
        }
    }

    async function startScan(event) {
        event.preventDefault();
        if (!folder.trim() || scanning || choosing) return;
        setScanning(true);
        setScanError('');
        setScanMessage('');
        try {
            const result = await request('/scans', {
                method: 'POST',
                headers: { 'Content-Type': 'application/json' },
                body: JSON.stringify({ folder: folder.trim() })
            });
            setSelected(String(result.scan_id));
            setPage('overview');
            setScanMessage('Scan #' + result.scan_id + ' completed successfully.');
        } catch (error) {
            setScanError(error.message);
        } finally {
            setScanning(false);
            refresh();
        }
    }

    return <div className="app-layout">
        <aside className="sidebar">
            <div className="brand">
                <span className="brand-mark"><Network size={23} strokeWidth={2.5} /></span>
                <div><strong>FileGenome</strong><small>Storage intelligence</small></div>
            </div>
            <nav className="navigation" aria-label="Main navigation">
                {NAV.map(({ id, label, icon: Icon }) => <button className={'nav-item ' + (page === id ? 'active' : '')}
                    key={id} aria-label={label} onClick={() => setPage(id)} aria-current={page === id ? 'page' : undefined}>
                    <Icon size={19} /><span>{label}</span>{page === id && <span className="nav-indicator" />}
                </button>)}
            </nav>
            <div className="side-footer">
                <div className="side-status"><i className={online ? 'online' : ''} />
                    <span>{health.loading ? 'Checking backend…' : online ? 'Engine API connected' : 'Backend offline'}</span></div>
                <small>{API_BASE.replace(/\/api$/, '')}</small>
                <div className="local-tag"><ShieldCheck size={15} /> Local · Read-only</div>
            </div>
        </aside>

        <main className="main">
            <header className="topbar">
                <div className="breadcrumb"><span>FileGenome</span><ChevronRight size={14} /> <strong>{title}</strong></div>
                <div className="top-actions">
                    <label className="scan-select"><span>Snapshot</span><select aria-label="Select scan" value={selected}
                        onChange={event => setSelected(event.target.value)}>
                        {!scans.length && <option value="">No scans</option>}
                        {scans.map(scan => <option key={scan.id} value={scan.id}>Scan #{scan.id} · {dateText(scan.scanned_at)}</option>)}
                    </select></label>
                    <button className="icon-button" aria-label="Refresh data" title="Refresh data" onClick={refresh} disabled={scanning}><RefreshCw size={19} /></button>
                </div>
            </header>
            <div className="page-content">
                <div className="page-heading"><div>
                    <h1>{title}</h1>
                    <p title={activeScan?.root_path}>{activeScan ? activeScan.root_path : 'Analyze local folders and discover related files.'}</p>
                </div>{activeScan && <span className="snapshot-tag"><Database size={15} /> Snapshot #{activeScan.id}</span>}</div>

                <section className="scan-panel" aria-label="Scan a folder">
                    <div className="scan-icon"><FolderOpen size={24} /></div>
                    <div className="scan-content">
                        <h2>Scan a folder</h2>
                        <form className="scan-form" onSubmit={startScan}>
                            <input aria-label="Absolute folder path" value={folder}
                                onChange={event => setFolder(event.target.value)}
                                placeholder="C:\Users\YourName\Documents" required disabled={scanning || choosing} />
                            {isDesktop && <button className="button secondary browse-button" type="button"
                                onClick={browseFolder} disabled={choosing || scanning}>
                                <FolderOpen size={18} /> {choosing ? 'Selecting…' : 'Browse'}
                            </button>}
                            <button className="button primary" type="submit"
                                disabled={!folder.trim() || scanning || choosing || !online || !health.data?.engine_available}>
                                {scanning ? <><Loader2 className="spinner" size={18} /> Scanning…</> : <><Search size={18} /> Start scan</>}
                            </button>
                        </form>
                        {scanning && <><div className="indeterminate"><div /></div><p className="muted" role="status">Scanning and analyzing the selected folder. Keep the backend running.</p></>}
                        {online && !health.data?.engine_available && <p className="inline-error">Build the C++ executable to enable scanning.</p>}
                        {scanError && <Notice error>{scanError}</Notice>}
                        {scanMessage && !scanning && <p className="success-message"><CheckCircle2 size={17} /> {scanMessage}</p>}
                    </div>
                </section>

                {health.error && <Notice error>{health.error}</Notice>}
                {history.error && <Notice error>{history.error}</Notice>}
                {page === 'history' ? <Resource resource={history}><ScanHistory scans={scans} selected={selected} onOpen={openScan} /></Resource>
                    : !selected ? (history.loading ? <Notice>Loading scan history…</Notice> : <Empty title="Start your first scan" text="Enter a folder path above. After the scan, your results will appear here." />)
                    : <Resource resource={summary}>
                        {summary.data && <React.Fragment key={selected + ':' + page}>
                            {page === 'overview' && <Overview summary={summary.data} onNavigate={setPage} />}
                            {page === 'files' && <Explorer id={selected} categories={summary.data.categories || []} revision={revision} />}
                            {page === 'duplicates' && <Duplicates id={selected} revision={revision} />}
                            {page === 'images' && <Relationships id={selected} revision={revision} imagesOnly />}
                            {page === 'graph' && <Relationships id={selected} revision={revision} />}
                        </React.Fragment>}
                    </Resource>}
            </div>
        </main>
    </div>;
}
