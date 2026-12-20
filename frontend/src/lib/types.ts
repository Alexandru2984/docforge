export interface User {
  id: string;
  email: string;
  display_name: string;
  role: 'user' | 'admin';
  status: 'active' | 'disabled';
  email_verified: boolean;
  totp_enabled: boolean;
  storage_quota_bytes: number;
  settings?: Record<string, unknown>;
}

export interface SessionPayload {
  user: User;
  csrf_token: string;
  storage_used: number;
  document_count: number;
  via_api_token?: boolean;
}

export interface SignatureInfo {
  field: string;
  subfilter?: string;
  has_byterange?: boolean;
  contents_bytes?: number;
  signing_time?: string;
  reason?: string;
  location?: string;
  covers_whole_file?: boolean;
  trailing_bytes?: number;
  signer_subject?: string;
  signer_issuer?: string;
  self_signed?: boolean;
  valid_from?: string;
  valid_until?: string;
  cert_expired?: boolean;
  cert_count?: number;
}

export interface FormField {
  name: string;
  type: 'text' | 'button' | 'checkbox' | 'radio' | 'choice' | 'signature' | 'unknown';
  value: string;
  read_only: boolean;
  required?: boolean;
  multiline?: boolean;
  options?: string[];
  choices?: Array<{ value: string; label: string }>;
  selected_values?: string[];
  multi_select?: boolean;
  max_length?: number;
  default?: string;
}

export interface OutlineNode {
  title: string;
  page: number | null;
  children: OutlineNode[];
}

export interface DocumentAnalysis {
  type?: 'pdf' | 'image' | 'office' | 'text';
  encrypted?: boolean;
  page_count?: number;
  pages?: Array<{ width: number; height: number; rotation: number; boxes?: Record<string, number[]> }>;
  images?: number;
  max_image_pixels?: number;
  color_spaces?: string[];
  icc_profiles?: string[];
  transparency?: boolean;
  layers?: string[];
  declared_pdfa?: string[];
  declared_pdfx?: string[];
  pdf_version?: string;
  width?: number;
  height?: number;
  metadata?: Record<string, string>;
  signatures?: SignatureInfo[];
  signature_verification?: string | Array<{ text: string }>;
  form_fields?: FormField[];
  fonts?: Array<{ base_font: string; subtype: string; embedded: boolean }>;
  outline?: OutlineNode[];
  annotations?: Array<{
    page: number;
    index: number;
    subtype: string;
    name: string;
    title: string;
    contents: string;
    widget: boolean;
    rect: number[];
    color?: string | null;
    opacity?: number;
    border_width?: number;
  }>;
  annotation_count?: number;
  has_javascript?: boolean;
  has_open_action?: boolean;
  has_additional_actions?: boolean;
  has_xfa?: boolean;
  linearized?: boolean;
  links?: Array<{
    page: number;
    kind: string;
    target: string;
    suspicious?: boolean;
  }>;
  space_breakdown?: Record<string, number>;
  warnings?: string[];
  error?: string;
  detail?: string;
  generated?: boolean;
  source_job?: string;
}

export interface WorkflowStep {
  kind: string;
  mode: 'each' | 'combined';
  params: Record<string, unknown>;
}

export interface Workflow {
  id: string;
  name: string;
  description: string;
  steps: WorkflowStep[];
  created_at: string;
  updated_at: string;
}

export interface WorkflowRun extends Job {
  params?: {
    workflow_id?: string;
    workflow_name?: string;
    steps?: WorkflowStep[];
  };
}

export interface WorkflowCapability {
  kind: string;
  each: boolean;
  combined: boolean;
  min_inputs: number;
  max_inputs: number;
  input: string;
  batch: boolean;
}

export interface DocVersion extends Doc {
  is_current: boolean;
  is_root: boolean;
}

export interface VersionListResponse {
  root_id: string;
  current_id: string;
  total: number;
  versions: DocVersion[];
}

export interface Doc {
  id: string;
  name: string;
  mime: string;
  size_bytes: number;
  kind: 'original' | 'output';
  parent_id: string;
  version_group_id?: string;
  version_number?: number;
  version_name?: string;
  version_note?: string;
  version_operation?: string;
  folder_id: string;
  page_count: number;
  status: 'processing' | 'ready' | 'error';
  error: string;
  is_favorite: boolean;
  temporary: boolean;
  is_trashed?: boolean;
  trashed_at: string;
  source_job_id?: string;
  expires_at: string;
  created_at: string;
  updated_at: string;
  has_thumb: boolean;
  download_url: string;
  thumb_url?: string;
  tags: string[];
  analysis: DocumentAnalysis;
}

export interface Folder {
  id: string;
  name: string;
  created_at: string;
  document_count: number;
}

export interface JobResult {
  original_size?: number;
  output_size?: number;
  ratio?: number;
  target_met?: boolean;
  target_total_bytes?: number;
  target_bytes?: number;
  files?: Array<{
    input_id: string;
    name: string;
    mode: string;
    original_size: number;
    output_size: number;
    ratio: number;
    target_bytes?: number;
    target_met?: boolean;
  }>;
  added?: number;
  removed?: number;
  changed?: number;
  identical?: boolean;
  entries?: Array<{
    type: 'added' | 'removed' | 'changed';
    text?: string;
    before?: string;
    after?: string;
  }>;
  left?: { name: string; page_count: number; size_bytes: number };
  right?: { name: string; page_count: number; size_bytes: number };
  page_count_difference?: number;
  visual_summary?: {
    added: number;
    removed: number;
    changed: number;
    unchanged: number;
    truncated: boolean;
    tolerance: number;
    left_pages: number;
    right_pages: number;
  };
  visual_error?: string;
  page_summary?: {
    changed_pages: number[];
    added_pages: number[];
    removed_pages: number[];
    unchanged_pages: number;
    text_available: boolean;
  };
  metadata?: { left?: Record<string, string>; right?: Record<string, string> };
  verification?: { text_checked: boolean; terms_found: string[] };
  removed_pages?: number;
  pages_removed?: number[];
  languages?: string;
  page_count?: number;
  decorated_pages?: number;
  fields_filled?: number;
  preview?: string;
  workflow_id?: string;
  workflow_name?: string;
  steps?: Array<{
    index: number;
    kind: string;
    mode: 'each' | 'combined';
    status: string;
    outputs?: string[];
    error?: string;
  }>;
  kind?: string;
  succeeded?: number;
  failed?: number;
  partial?: boolean;
  mode?: string;
  repaired?: boolean;
  source_errors?: boolean;
  linearized?: boolean;
  conversion?: string;
  validation?: 'passed' | 'failed' | 'unavailable' | 'timed_out';
  profile?: string;
  validated_profile?: string;
  validator?: string;
  failures?: string[];
  output_names?: string[];
  summary?: Array<{
    index: number;
    page: number;
    rows: number;
    columns: number;
    preview: string[][];
  }>;
  items?: Array<{
    document_id: string;
    name: string;
    status: string;
    outputs?: string[];
    error?: string;
    error_code?: string;
  }>;
}

export interface Job {
  id: string;
  kind: string;
  status: 'queued' | 'running' | 'succeeded' | 'failed' | 'canceled';
  progress: number;
  error: string;
  error_code: string;
  internal: boolean;
  created_at: string;
  started_at: string;
  finished_at: string;
  expires_at: string;
  input_ids: string[];
  output_ids: string[];
  result: JobResult;
  params?: Record<string, unknown>;
}

export interface Capabilities {
  name: string;
  version: string;
  public_url: string;
  registration_mode: 'open' | 'invite' | 'closed';
  require_email_verification: boolean;
  max_upload_bytes: number;
  user_quota_bytes: number;
  max_pages: number;
  mail_configured: boolean;
  email_delivery_note: string;
  features: Record<string, boolean>;
  tools: Record<string, boolean>;
  input_formats: string[];
  ocr_languages: string[];
}

export interface DocumentListResponse {
  documents: Doc[];
  total: number;
  page: number;
  limit: number;
  storage_used: number;
  storage_quota: number;
}

export interface JobListResponse {
  jobs: Job[];
  total: number;
  page: number;
  limit: number;
}

export interface AdminStats {
  users: { total: number; active: number; verified: number };
  documents: { count: number; bytes: number };
  jobs: Record<string, number>;
  queue: Record<string, number>;
  email: Record<string, unknown>;
  features: Record<string, boolean>;
  settings: Record<string, unknown>;
  backup?: {
    available: boolean;
    status?: string;
    message?: string;
    started_at?: string;
    finished_at?: string;
    local_path?: string;
    documents?: number;
    offsite?: string;
    offsite_detail?: string;
  };
  version: string;
}

export interface AdminUser {
  id: string;
  email: string;
  display_name: string;
  role: 'user' | 'admin';
  status: 'active' | 'disabled';
  email_verified: boolean;
  totp_enabled: boolean;
  storage_quota_bytes: number;
  storage_used: number;
  document_count: number;
  created_at: string;
  last_login_at: string;
}

export interface OverviewStats {
  document_count: number;
  storage_used: number;
  storage_quota: number;
  jobs: Record<string, number>;
  activity: Array<{ day: string; documents: number; jobs: number }>;
  types: Record<string, { count: number; bytes: number }>;
}

export interface DraftSummary {
  id: string;
  document_id: string;
  document_name: string;
  name: string;
  page_count: number;
  version: number;
  created_at: string;
  updated_at: string;
  payload_bytes: number;
  payload?: { pages: Record<string, unknown[]> };
}

export interface ShareLink {
  id: string;
  document_id: string;
  document_name: string;
  password_protected: boolean;
  max_downloads: number | null;
  download_count: number;
  expires_at: string;
  created_at: string;
  last_downloaded_at: string | null;
  exhausted: boolean;
}

export interface PublicShare {
  name: string;
  mime: string;
  size_bytes: number;
  page_count: number;
  expires_at: string;
  password_protected: boolean;
  downloads_remaining: number | null;
}
