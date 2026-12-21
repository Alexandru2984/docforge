import {
  createContext,
  useCallback,
  useContext,
  useEffect,
  useMemo,
  useState,
  type ReactNode,
} from 'react';
import { useLocation } from 'react-router-dom';
import { publicRoute } from '@/lib/publicRoutes';
import { safeStorageGet, safeStorageSet } from '@/lib/utils';
import { loadToolSeoRo } from '@/lib/seo';

export type Language = 'en' | 'ro';

export const enPublic: Record<string, string> = {
  "nav.features": "Features",
  "nav.workspace": "Document workspace",
  "nav.language": "Change language",
  "error.totpAlreadyEnabled": "Two-factor authentication is already enabled.",
  "nav.tools": "Tools",
  "nav.privacy": "Privacy",
  "nav.help": "Help",
  "nav.login": "Sign in",
  "nav.register": "Create account",
  "nav.openApp": "Open workspace",
  "nav.library": "Library",
  "nav.drafts": "Drafts",
  "nav.trash": "Trash",
  "nav.jobs": "Jobs",
  "nav.workflows": "Workflows",
  "nav.batch": "Batch",
  "nav.settings": "Settings",
  "nav.security": "Security",
  "nav.admin": "Administration",
  "nav.dashboard": "Overview",
  "nav.logout": "Sign out",
  "nav.account": "Account",
  "nav.menu": "Open menu",
  "nav.closeMenu": "Close menu",
  "landing.badge": "Private by design · Self-hosted",
  "landing.title": "Documents, without compromise.",
  "landing.subtitle": "A complete document workspace for PDFs, scans and office files. Merge, edit, OCR, redact, compress and inspect — processed on our own infrastructure, never sent to AI services.",
  "landing.ctaPrimary": "Start working",
  "landing.ctaSecondary": "Explore tools",
  "landing.trust1": "No AI providers",
  "landing.trust2": "No tracking scripts",
  "landing.trust3": "Romanian + English OCR",
  "landing.toolsTitle": "Everything you need, in one workspace",
  "landing.toolsSubtitle": "Focused tools for real document work. No upload limits hidden behind marketing pages, no watermarks on your results.",
  "landing.viewAll": "View all tools",
  "landing.formatsTitle": "Formats that matter",
  "landing.formatsSubtitle": "PDF, scans and office documents. Common image formats for conversion and OCR.",
  "landing.howTitle": "How it works",
  "landing.step1Title": "Upload",
  "landing.step1Body": "Drag a document into the library or process it temporarily without keeping it.",
  "landing.step2Title": "Work",
  "landing.step2Body": "Use the viewer, editor, page tools, OCR, compression, redaction and more.",
  "landing.step3Title": "Download",
  "landing.step3Body": "Get a new file. Originals stay untouched unless you explicitly delete them.",
  "landing.privacyTitle": "Your documents stay yours",
  "landing.privacyBody": "DocForge runs on a private server. Document contents are never sent to external AI providers, analytics services or third-party processing APIs. Email is only used for account messages.",
  "landing.privacyPoint1": "Private storage outside the public web root",
  "landing.privacyPoint2": "Per-user isolation and quotas",
  "landing.privacyPoint3": "Signed-document warnings before any transformation",
  "landing.privacyPoint4": "No advertising, no behavioural analytics",
  "landing.footerTagline": "A private document workspace.",
  "landing.footerProduct": "Product",
  "landing.footerResources": "Resources",
  "landing.footerLegal": "Legal",
  "landing.footerLimits": "Limits & formats",
  "landing.footerApi": "API documentation",
  "landing.footerStatus": "Service status",
  "landing.openSource": "Built with open standards, not lock-in.",
  "auth.email": "Email",
  "auth.password": "Password",
  "auth.confirmPassword": "Confirm password",
  "auth.displayName": "Display name",
  "auth.invite": "Invitation code",
  "auth.signIn": "Sign in",
  "auth.signingIn": "Signing in…",
  "auth.createAccount": "Create account",
  "auth.creating": "Creating account…",
  "auth.forgot": "Forgot password?",
  "auth.noAccount": "Need an account?",
  "auth.haveAccount": "Already have an account?",
  "auth.loginTitle": "Welcome back",
  "auth.loginSubtitle": "Sign in to your private document workspace.",
  "auth.registerTitle": "Create your account",
  "auth.registerSubtitle": "DocForge keeps your documents private. Registration may require an invitation.",
  "auth.verifyTitle": "Verify your email",
  "auth.verifySubtitle": "Open the verification link from your inbox.",
  "auth.verifyButton": "Verify email",
  "auth.verified": "Email verified. You can now sign in.",
  "auth.forgotTitle": "Reset your password",
  "auth.forgotSubtitle": "If the address exists, a reset link will be sent. Without email delivery configured, ask an administrator for a reset link.",
  "auth.sendReset": "Send reset link",
  "auth.resetTitle": "Choose a new password",
  "auth.resetSubtitle": "Set a new password for your account.",
  "auth.resetButton": "Reset password",
  "auth.passwordHint": "At least 12 characters. Avoid your email address and common passwords.",
  "auth.totpTitle": "Two-factor verification",
  "auth.totpSubtitle": "Enter the 6-digit code from your authenticator app.",
  "auth.totpCode": "Authentication code",
  "auth.verifyCode": "Verify code",
  "auth.registrationClosed": "Registration is currently closed. Ask an administrator for an invitation.",
  "auth.inviteRequired": "An invitation code is required to register.",
  "auth.loggedOut": "You have been signed out.",
  "auth.terms": "By creating an account you agree to use DocForge responsibly and only process documents you are authorized to handle.",
  "common.save": "Save",
  "common.saving": "Saving…",
  "common.cancel": "Cancel",
  "common.delete": "Delete",
  "common.duplicated": "Duplicated",
  "common.rename": "Rename",
  "common.download": "Download",
  "common.open": "Open",
  "common.close": "Close",
  "common.edit": "Edit",
  "common.create": "Create",
  "common.search": "Search",
  "common.loading": "Loading…",
  "common.progress": "Progress",
  "common.retry": "Try again",
  "common.error": "Something went wrong",
  "common.required": "Required",
  "common.optional": "Optional",
  "common.yes": "Yes",
  "common.no": "No",
  "common.back": "Back",
  "common.next": "Next",
  "common.all": "All",
  "common.none": "None",
  "common.processing": "Processing",
  "common.ready": "Ready",
  "common.failed": "Failed",
  "common.canceled": "Canceled",
  "common.queued": "Queued",
  "common.running": "Running",
  "common.succeeded": "Completed",
  "common.untitled": "Untitled document",
  "common.copy": "Copy",
  "common.copied": "Copied",
  "common.more": "More actions",
  "common.select": "Select",
  "common.selected": "selected",
  "common.upload": "Upload",
  "common.uploading": "Uploading…",
  "common.chooseFiles": "Choose files",
  "common.dropFiles": "Drop files here",
  "common.or": "or",
  "common.temporary": "Temporary processing",
  "common.temporaryHint": "Temporary uploads and results are deleted automatically after the retention period.",
  "common.permanent": "Keep in library",
  "common.expires": "Expires",
  "common.never": "Never",
  "common.pages": "pages",
  "common.page": "Page",
  "common.size": "Size",
  "common.date": "Date",
  "common.name": "Name",
  "common.status": "Status",
  "common.actions": "Actions",
  "common.details": "Details",
  "common.confirm": "Confirm",
  "common.continue": "Continue",
  "common.warning": "Warning",
  "common.unknown": "Unknown",
  "common.version": "Version",
  "common.refresh": "Refresh",
  "common.apply": "Apply",
  "common.reset": "Reset",
  "common.add": "Add",
  "common.remove": "Remove",
  "common.hide": "Hide",
  "common.show": "Show",
  "common.learnMore": "Learn more",
  "common.enabled": "Enabled",
  "common.disabled": "Disabled",
  "common.active": "Active",
  "common.auto": "Automatic",
  "common.custom": "Custom",
  "common.bytes": "bytes",
  "common.unsaved": "Unsaved changes",
  "common.dismiss": "Dismiss",
  "palette.title": "Command palette",
  "palette.open": "Open command palette",
  "library.upload": "Upload documents",
  "library.noResults": "No documents match your filters.",
  "library.storage": "Storage",
  "editor.color": "Color",
  "tools.title": "Document tools",
  "tools.subtitle": "Purpose-built operations for PDFs, scans and office documents.",
  "tools.searchPlaceholder": "Search tools…",
  "tools.categoryPdf": "PDF pages",
  "tools.categoryConvert": "Conversion",
  "tools.categoryOptimize": "Optimize",
  "tools.categorySecurity": "Security & privacy",
  "tools.categoryEdit": "Edit & annotate",
  "tools.categoryAnalyze": "Analyze",
  "tools.selectDocuments": "Select documents",
  "tools.needOne": "Select exactly one document.",
  "tools.needTwo": "Select exactly two documents.",
  "tools.needMany": "Select at least two documents.",
  "tools.run": "Run tool",
  "tools.running": "Starting…",
  "tools.options": "Options",
  "tools.inputs": "Inputs",
  "tools.uploadFirst": "Upload files to use with this tool",
  "tools.noDocuments": "No matching documents. Upload a file or clear the search.",
  "tools.signatureWarning": "One or more selected documents contain digital signatures. Confirm that you understand the output will be an unsigned copy.",
  "tools.confirmSignatures": "I understand and want to continue",
  "tools.repairSignatureWarning": "The damaged file could not be checked for digital signatures. Repair may invalidate them.",
  "tools.outputName": "Output file name",
  "tools.notAvailable": "This tool is not available on this server.",
  "tool.merge": "Merge PDFs",
  "tool.mergeDesc": "Combine several PDFs into one document, preserving page order.",
  "tool.split": "Split PDF",
  "tool.splitDesc": "Split into individual pages, chunks or custom ranges.",
  "tool.compress": "Compress PDF",
  "tool.compressDesc": "Reduce file size with lossless optimization or image downsampling.",
  "tool.ocr": "OCR scanned documents",
  "tool.ocrDesc": "Create searchable PDFs with Romanian and English recognition.",
  "tool.images_to_pdf": "Images to PDF",
  "tool.images_to_pdfDesc": "Combine images into a clean PDF with optional page size and margins.",
  "tool.pdf_to_images": "PDF to images",
  "tool.pdf_to_imagesDesc": "Render selected pages as PNG or JPEG files.",
  "tool.pdf_to_text": "Extract text",
  "tool.pdf_to_textDesc": "Extract selectable text from a PDF into a plain text file.",
  "tool.office_to_pdf": "Office to PDF",
  "tool.office_to_pdfDesc": "Convert Word, Excel, PowerPoint, ODT, ODS, ODP, RTF or text to PDF.",
  "tool.extract_pages": "Extract pages",
  "tool.extract_pagesDesc": "Create a new PDF from selected pages.",
  "tool.remove_pages": "Remove pages",
  "tool.remove_pagesDesc": "Delete selected pages and keep the rest.",
  "tool.reorder_pages": "Reorder pages",
  "tool.reorder_pagesDesc": "Arrange pages in a custom order.",
  "tool.rotate_pages": "Rotate pages",
  "tool.rotate_pagesDesc": "Rotate all or selected pages by 90, 180 or 270 degrees.",
  "tool.reverse_pages": "Reverse pages",
  "tool.reverse_pagesDesc": "Reverse the page order of the document.",
  "tool.odd_even": "Separate odd / even pages",
  "tool.odd_evenDesc": "Create two PDFs with odd and even pages for duplex workflows.",
  "tool.insert_blank": "Insert blank pages",
  "tool.insert_blankDesc": "Insert one or more blank pages at a chosen position.",
  "tool.nup": "N-up layout",
  "tool.nupDesc": "Arrange several pages on each sheet for handouts or printing.",
  "tool.booklet": "Booklet imposition",
  "tool.bookletDesc": "Create a saddle-stitch booklet with correctly ordered spreads.",
  "tool.crop_pages": "Crop margins",
  "tool.crop_pagesDesc": "Crop an equal margin from every side of selected pages.",
  "tool.extract_attachments": "Extract attachments",
  "tool.extract_attachmentsDesc": "Extract files embedded as PDF attachments into a ZIP archive.",
  "tool.pdfa": "Convert to PDF/A",
  "tool.pdfaDesc": "Create a PDF/A-2b archival copy with Ghostscript and validate it independently with veraPDF.",
  "tool.watermark": "Watermark",
  "tool.watermarkDesc": "Apply a visible diagonal text watermark.",
  "tool.page_numbers": "Page numbers",
  "tool.page_numbersDesc": "Add page numbers or custom headers and footers.",
  "tool.metadata_edit": "Edit metadata",
  "tool.metadata_editDesc": "Set title, author, subject, keywords and document properties.",
  "tool.metadata_strip": "Remove metadata",
  "tool.metadata_stripDesc": "Strip document information and XMP metadata.",
  "tool.sanitize": "Sanitize document",
  "tool.sanitizeDesc": "Remove metadata, actions, attachments, forms or annotations.",
  "tool.encrypt": "Protect with password",
  "tool.encryptDesc": "Encrypt with AES-256 and optional permission restrictions.",
  "tool.decrypt": "Remove password",
  "tool.decryptDesc": "Create an unlocked copy using the correct password.",
  "tool.redact": "Redact content",
  "tool.redactDesc": "Permanently remove content in marked areas by rasterizing affected pages.",
  "tool.extract_images": "Extract images",
  "tool.extract_imagesDesc": "Extract embedded images into a ZIP archive.",
  "tool.remove_blank": "Remove blank pages",
  "tool.remove_blankDesc": "Detect and remove visually blank pages.",
  "tool.pdf_to_docx": "PDF to Word",
  "tool.pdf_to_docxDesc": "Reconstruct an editable DOCX locally with text-first or best-effort layout modes.",
  "tool.extract_tables": "Extract tables",
  "tool.extract_tablesDesc": "Detect text-based tables and export them as CSV or XLSX worksheets.",
  "tool.repair_pdf": "Repair PDF",
  "tool.repair_pdfDesc": "Attempt structural repair with qpdf and validate the recovered PDF.",
  "tool.linearize_pdf": "Linearize PDF",
  "tool.linearize_pdfDesc": "Create a linearized PDF for progressive viewing; this does not guarantee a smaller file.",
  "tool.compare": "Compare documents",
  "tool.compareDesc": "Compare text and structure, with a side-by-side viewer.",
  "tool.editor_export": "Export editor overlay",
  "tool.editor_exportDesc": "Internal operation used by the document editor.",
  "tool.fill_forms": "Fill PDF forms",
  "tool.fill_formsDesc": "Fill AcroForm text, choice and checkbox fields without flattening.",
  "tool.flatten_forms": "Flatten PDF forms",
  "tool.flatten_formsDesc": "Render filled form values into ordinary page content and remove interactivity.",
  "tool.pages": "Pages",
  "tool.pagesHint": "Examples: 1-3, 5, 8-z. Leave empty for all pages.",
  "tool.watermarkText": "Watermark text",
  "tool.watermarkOpacity": "Opacity (%)",
  "tool.watermarkAngle": "Angle",
  "tool.fontSize": "Font size",
  "tool.pageNumberText": "Text template",
  "tool.position": "Position",
  "tool.bottomCenter": "Bottom center",
  "tool.bottomLeft": "Bottom left",
  "tool.bottomRight": "Bottom right",
  "tool.topCenter": "Top center",
  "tool.topLeft": "Top left",
  "tool.topRight": "Top right",
  "tool.startAt": "Start numbering at",
  "settings.theme": "Theme",
  "settings.themeLight": "Light",
  "settings.themeDark": "Dark",
  "settings.themeSystem": "System",
  "admin.emailStatus": "Email delivery",
  "admin.emailConfigured": "Resend configured",
  "admin.emailNotConfigured": "Not configured",
  "admin.maxPages": "Maximum pages per PDF",
  "help.title": "Help & documentation",
  "help.subtitle": "How DocForge handles documents, limits and signatures.",
  "help.startTitle": "Getting started",
  "help.startBody": "Upload a document to your private library, open it in the viewer, or pick a tool directly. Every operation creates a new file; originals are never overwritten.",
  "help.viewerTitle": "Viewer and editor",
  "help.viewerBody": "The viewer supports selection, search, thumbnails, outline, rotation, zoom and password-protected PDFs. The editor adds overlays: text, images, shapes, ink, highlights and visual signatures.",
  "help.signaturesTitle": "Digital signatures",
  "help.signaturesBody": "DocForge detects and verifies supported PDF signatures with Poppler and OpenSSL-backed tooling. Signature trust is separate from cryptographic integrity. Transformations always create an unsigned copy and require explicit confirmation.",
  "help.redactionTitle": "Redaction",
  "help.redactionBody": "Area redaction rasterizes affected pages and destroys their text layer, embedded annotations and previous content on those pages. The original file remains unchanged. Non-redacted pages keep their structure.",
  "help.ocrTitle": "OCR",
  "help.ocrBody": "Tesseract and OCRmyPDF generate searchable PDFs. Romanian and English language packs are installed. Scanned pages, low-quality images and unusual layouts may produce imperfect text.",
  "help.limitsTitle": "Limits",
  "help.limitsBody": "Uploads are limited by size, page count and account quota. Jobs run with timeouts and bounded concurrency. Temporary files are cleaned automatically.",
  "help.apiTitle": "REST API",
  "help.apiBody": "Create a scoped API token in Settings and use the versioned API. Administrative endpoints are browser-session only.",
  "help.apiLink": "Read the OpenAPI specification",
  "help.troubleshootingTitle": "Troubleshooting",
  "help.troubleshootingBody": "If a password-protected file fails, unlock it first. If OCR fails, check the language pack and page limit. If a job is interrupted, retry it from Jobs; the queue is durable across restarts.",
  "help.contactTitle": "Need help?",
  "help.contactBody": "DocForge is self-hosted. Contact the administrator of this instance for account or access issues.",
  "privacy.title": "Privacy",
  "privacy.subtitle": "What DocForge stores, what it never sends, and how long it keeps things.",
  "privacy.localTitle": "Local processing",
  "privacy.localBody": "Documents are processed on the DocForge server. No document contents are sent to AI providers, external conversion services or advertising networks.",
  "privacy.storageTitle": "Storage",
  "privacy.storageBody": "Originals and generated results are stored in a private directory outside the public web root, with randomized internal filenames and per-user ownership checks.",
  "privacy.emailTitle": "Email",
  "privacy.emailBody": "Resend is used only for transactional account email: verification, password reset and invitations. Documents are never attached to or described in email.",
  "privacy.analyticsTitle": "Analytics",
  "privacy.analyticsBody": "DocForge does not include advertising, third-party analytics, fingerprinting or tracking scripts.",
  "privacy.retentionTitle": "Retention and deletion",
  "privacy.retentionBody": "Temporary uploads and outputs expire automatically. Library documents remain until you delete them or your account is removed. Server backups may retain copies for their own retention window.",
  "privacy.signaturesTitle": "Signatures and redaction",
  "privacy.signaturesBody": "Signed documents are inspected before transformation and require explicit confirmation. Redaction destroys content in marked areas by rasterizing affected pages.",
  "privacy.contactTitle": "Contact",
  "privacy.contactBody": "For privacy questions or data removal requests, contact the administrator of this DocForge instance.",
  "error.generic": "Something went wrong. Try again.",
  "error.network": "Network unavailable. Check your connection.",
  "error.unauthorized": "Sign in to continue.",
  "error.forbidden": "You do not have permission for this action.",
  "error.notFound": "Not found.",
  "error.rateLimited": "Too many requests. Wait a moment and try again.",
  "error.invalidCredentials": "Invalid email or password.",
  "error.emailExists": "An account with this email already exists.",
  "error.inviteRequired": "An invitation code is required.",
  "error.invalidInvite": "The invitation is invalid or expired.",
  "error.registrationClosed": "Registration is closed.",
  "error.weakPassword": "Choose a stronger password.",
  "error.emailUnverified": "Verify your email address before signing in.",
  "error.quotaExceeded": "Your storage quota is full.",
  "error.uploadFailed": "The upload failed.",
  "error.unsupportedType": "This file type is not supported.",
  "error.fileTooLarge": "The file is too large.",
  "error.documentNotReady": "Wait for document analysis to finish.",
  "error.encrypted": "Unlock the PDF before using this tool.",
  "error.passwordRequired": "A document password is required.",
  "error.signatureConfirmationRequired": "Confirm that the operation may invalidate digital signatures.",
  "error.jobNotReady": "The job has not produced results yet.",
  "error.invalidPassword": "The password is incorrect.",
  "error.mfaRequired": "Two-factor authentication is required.",
  "error.sessionExpired": "Your session expired. Sign in again.",
  "error.toolMissing": "A required document tool is unavailable on this server.",
  "error.processingFailed": "The document operation failed.",
  "error.documentError": "The document is invalid or damaged.",
  "error.tooManyJobs": "Too many active jobs. Wait for one to finish.",
  "error.rateLimit": "Too many attempts. Try again later.",
  "error.copy": "Copy failed",
  "error.clipboard": "Clipboard access is unavailable.",
  "notfound.title": "Page not found",
  "notfound.body": "The page you requested does not exist or was moved.",
  "notfound.home": "Back to home",
  "footer.product": "Product",
  "footer.resources": "Resources",
  "footer.legal": "Legal",
  "footer.tools": "Tools",
  "footer.help": "Help",
  "footer.privacy": "Privacy",
  "footer.api": "API",
  "footer.login": "Sign in",
  "footer.copyright": "DocForge. Private document processing.",
  "error.invalidCode": "The verification code is invalid or was already used.",
  "error.mfaLocked": "Too many invalid codes. Sign in again.",
  "error.invalidLink": "This link is invalid or has expired.",
  "auth.useRecoveryCode": "Use a recovery code instead",
  "auth.useAuthenticator": "Use an authenticator code",
  "auth.recoveryCode": "Recovery code",
  "error.bundleTooLarge": "The selected files exceed 1 GB. Download them in smaller groups.",
  "error.invalidInput": "The request contains an invalid value.",
  "error.folderExists": "A folder with this name already exists.",
  "nav.mobile": "Quick navigation",
  "landing.mockDocument": "Service agreement",
  "landing.mockMeta": "4 pages · 1.2 MB · signature detected",
  "landing.mockSignature": "Digital signature found",
  "landing.mockRedaction": "Redaction",
  "landing.mockPrivate": "Private processing",
  "common.showMore": "Show more",
  "common.showLess": "Show less",
  "local.title": "Try it now in your browser",
  "local.badge": "No upload",
  "local.body": "This version runs entirely on your device: files are not uploaded and no account is needed.",
  "local.dropPdf": "Drop a PDF here or tap to choose one",
  "local.dropPdfs": "Drop PDF files here or tap to choose them",
  "local.dropImages": "Drop images here or tap to choose them (JPG, PNG, WebP, GIF, BMP)",
  "local.limits": "Up to {files} files, {size} each, 250 MB in total.",
  "local.skipped": "Some files were skipped because their type is not supported by this tool.",
  "local.image": "Image",
  "local.reading": "Reading…",
  "local.pageCount": "{count} pages",
  "local.moveUp": "Move {name} up",
  "local.moveDown": "Move {name} down",
  "local.remove": "Remove {name}",
  "local.removeHint": "Pages to remove, for example 2, 5-7 or z for the last page.",
  "local.reorderHint": "Listed pages come first, in this order; the remaining pages keep their order. Example: 3, 1, 2.",
  "local.angle": "Rotation",
  "local.angle90": "90° clockwise",
  "local.angle180": "180°",
  "local.angle270": "90° counter-clockwise",
  "local.parity": "Keep",
  "local.odd": "Odd pages (1, 3, 5…)",
  "local.even": "Even pages (2, 4, 6…)",
  "local.pageSize": "Page size",
  "local.fitImage": "Same as the image",
  "local.fidelity": "The in-browser version copies pages into a new PDF, so bookmarks, form fields and document properties are not kept. The server tool preserves them.",
  "local.run": "Process and download",
  "local.working": "Working…",
  "local.done": "Done — the file was downloaded.",
  "local.downloadAgain": "Download again",
  "local.reset": "Start over",
  "local.inBrowser": "Works in your browser",
  "local.error.invalid_pages": "Check the page list, for example 1-3, 5, 8-z.",
  "local.error.encrypted": "This PDF is password-protected. Remove the password with the server tool first.",
  "local.error.invalid_pdf": "This file could not be read as a PDF.",
  "local.error.too_large": "The files are too large for in-browser processing.",
  "local.error.too_many_files": "Too many files for one run.",
  "local.error.no_pages_left": "The result would have no pages.",
  "local.error.unsupported_image": "One of the images could not be read.",
  "local.error.missing_input": "Add the files to process first (at least two PDFs for merging).",
  "local.error.unknown": "Processing failed in the browser. Try the server version of this tool.",
  "local.limitsSingle": "One PDF, up to {size}.",
  "share.invalidLimit": "The download limit must be a whole number between 1 and 10000.",
  "sharePage.title": "Shared document",
  "sharePage.unavailable": "Link unavailable",
  "sharePage.notFound": "This link does not exist or was revoked by its owner.",
  "sharePage.expired": "This link has expired. Ask the sender for a new one.",
  "sharePage.exhausted": "This link has reached its download limit.",
  "sharePage.protected": "Password required",
  "sharePage.protectedBody": "The sender protected this document with a password.",
  "sharePage.unlock": "Continue",
  "sharePage.expiresAt": "Available until",
  "sharePage.remaining": "Downloads left",
  "sharePage.started": "Your download should start in a moment.",
  "sharePage.privacy": "Shared privately through DocForge. No ads, no trackers.",
  "sharePage.tryTools": "Try the free PDF tools",
  "sharePage.signup": "Create a free account",
  "error.shareLimit": "You have too many active links. Revoke some before creating more.",
  "error.featureDisabled": "This feature is disabled on this server.",
  "error.sharePassword": "Link passwords must have 6 to 200 characters.",
  "shortcuts.title": "Keyboard shortcuts",
  "quota.title": "Storage is {percent}% full.",
  "quota.body": "Empty the trash or delete old versions to free space.",
  "common.skipToContent": "Skip to content",
  "common.loadMore": "Load more ({loaded} / {total})",
  "common.showAll": "Show all {count}",
  "common.order": "Order",
  "common.moveUp": "Move up",
  "common.moveDown": "Move down",
  "error.boundaryTitle": "Something went wrong",
  "error.boundaryBody": "The interface encountered an unexpected error. Reloading usually fixes it.",
  "error.boundaryReload": "Reload",
  "error.boundaryHome": "Home",
  "error.passwordMismatch": "Passwords do not match.",
  "error.invalidJson": "Invalid JSON",
  "tool.split_bookmarks": "Split by bookmarks",
  "tool.split_bookmarksDesc": "Split a PDF into separate files using its table of contents bookmarks.",
  "tool.split_size": "Split by file size",
  "tool.split_sizeDesc": "Split a large PDF into chunks that stay below a target megabyte limit.",
  "tool.scan_cleanup": "Clean up scanned PDF",
  "tool.scan_cleanupDesc": "Enhance contrast, convert to grayscale or black & white, trim dark borders, deskew and optionally run OCR.",
  "page.admin": "Administration",
  "page.annotations": "Annotations",
  "page.login": "Sign in",
  "page.register": "Create account",
  "page.verifyEmail": "Verify email",
  "page.forgotPassword": "Reset password",
  "page.resetPassword": "Reset password",
  "page.batch": "Batch processing",
  "page.bookmarks": "Bookmarks",
  "page.compare": "Compare",
  "page.overview": "Overview",
  "page.drafts": "Editor drafts",
  "page.editor": "Editor",
  "page.inspect": "Technical inspection",
  "page.jobs": "Jobs",
  "page.job": "Job",
  "page.library": "Library",
  "page.notFound": "Page not found",
  "page.organize": "Organize pages",
  "page.settings": "Settings",
  "page.security": "Security",
  "page.trash": "Trash",
  "page.workflows": "Workflows",
  "page.workflowEditor": "Workflow editor",
};

let enAppDict: Record<string, string> | null = null;
let roPublicDict: Record<string, string> | null = null;
let roAppDict: Record<string, string> | null = null;

let enAppPromise: Promise<Record<string, string>> | null = null;
let roPublicPromise: Promise<Record<string, string>> | null = null;
let roAppPromise: Promise<Record<string, string>> | null = null;

export function isWorkspaceReady(lang: Language): boolean {
  if (lang === 'ro') return roPublicDict !== null && roAppDict !== null && enAppDict !== null;
  return enAppDict !== null;
}

export function loadPublicLanguage(lang: Language): Promise<void> {
  if (lang === 'en') return Promise.resolve();
  if (roPublicDict) return loadToolSeoRo().then(() => undefined);
  if (!roPublicPromise) {
    roPublicPromise = Promise.all([import('./i18n-ro-public'), loadToolSeoRo()]).then(([mod]) => {
      roPublicDict = mod.roPublic;
      return mod.roPublic;
    });
  }
  return roPublicPromise.then(() => undefined);
}

export function loadWorkspaceLanguage(lang: Language): Promise<void> {
  if (!enAppPromise) {
    enAppPromise = import('./i18n-en-app').then((mod) => {
      enAppDict = mod.enApp;
      return mod.enApp;
    });
  }
  const tasks: Promise<unknown>[] = [enAppPromise];
  if (lang === 'ro') {
    tasks.push(loadPublicLanguage('ro'));
    if (!roAppPromise) {
      roAppPromise = import('./i18n-ro-app').then((mod) => {
        roAppDict = mod.roApp;
        return mod.roApp;
      });
    }
    tasks.push(roAppPromise);
  }
  return Promise.all(tasks).then(() => undefined);
}

export function loadLanguage(lang: Language, includeWorkspace = false): Promise<void> {
  return includeWorkspace ? loadWorkspaceLanguage(lang) : loadPublicLanguage(lang);
}

interface I18nValue {
  language: Language;
  workspaceReady: boolean;
  setLanguage: (language: Language) => void;
  t: (key: string, vars?: Record<string, string | number>) => string;
}

const I18nContext = createContext<I18nValue | null>(null);

export function initialLanguage(): Language {
  const route = publicRoute(window.location.pathname);
  if (route) return route.language;
  const saved = safeStorageGet('local', 'docforge-language');
  if (saved === 'en' || saved === 'ro') return saved;
  return navigator.language?.toLowerCase().startsWith('ro') ? 'ro' : 'en';
}

export function I18nProvider({ children }: { children: ReactNode }) {
  const [preference, setLanguageState] = useState<Language>(() => {
    const saved = safeStorageGet('local', 'docforge-language');
    if (saved === 'en' || saved === 'ro') return saved;
    return navigator.language?.toLowerCase().startsWith('ro') ? 'ro' : 'en';
  });
  const [revision, setRevision] = useState(0);
  const { pathname } = useLocation();
  const language = publicRoute(pathname)?.language ?? preference;
  const inWorkspace = pathname === '/app' || pathname.startsWith('/app/');
  const workspaceReady = !inWorkspace || isWorkspaceReady(language);

  useEffect(() => {
    document.documentElement.lang = language;
    const needsPublicRo = language === 'ro' && !roPublicDict;
    const needsWorkspace = inWorkspace && !isWorkspaceReady(language);
    if (!needsPublicRo && !needsWorkspace) return;
    let active = true;
    const loader = needsWorkspace
      ? loadWorkspaceLanguage(language)
      : loadPublicLanguage(language);
    void loader.then(() => {
      if (active) setRevision((v) => v + 1);
    });
    return () => {
      active = false;
    };
  }, [language, inWorkspace]);

  const setLanguage = useCallback(
    (next: Language) => {
      safeStorageSet('local', 'docforge-language', next);
      const needsLoad =
        (next === 'ro' && !roPublicDict) ||
        (inWorkspace && !isWorkspaceReady(next));
      if (needsLoad) {
        const loader = inWorkspace
          ? loadWorkspaceLanguage(next)
          : loadPublicLanguage(next);
        void loader.then(() => {
          setRevision((v) => v + 1);
          setLanguageState(next);
        });
        return;
      }
      setLanguageState(next);
    },
    [inWorkspace],
  );

  const t = useCallback(
    (key: string, vars?: Record<string, string | number>) => {
      void revision;
      let text: string | undefined;
      if (language === 'ro') {
        text = roPublicDict?.[key] ?? roAppDict?.[key];
      }
      if (text === undefined) {
        text = enPublic[key] ?? enAppDict?.[key] ?? key;
      }
      if (vars) {
        for (const [name, value] of Object.entries(vars)) {
          text = text.replaceAll(`{${name}}`, String(value));
        }
      }
      return text;
    },
    [language, revision],
  );

  const value = useMemo(
    () => ({ language, workspaceReady, setLanguage, t }),
    [language, workspaceReady, setLanguage, t],
  );

  return <I18nContext.Provider value={value}>{children}</I18nContext.Provider>;
}

export function useI18n() {
  const context = useContext(I18nContext);
  if (!context) throw new Error('useI18n must be used inside I18nProvider');
  return context;
}

export function errorMessage(t: I18nValue['t'], error: unknown): string {
  const code =
    error && typeof error === 'object' && 'code' in error
      ? String((error as { code: string }).code)
      : '';
  const mapped: Record<string, string> = {
    invalid_credentials: 'error.invalidCredentials',
    email_taken: 'error.emailExists',
    invite_required: 'error.inviteRequired',
    invalid_invite: 'error.invalidInvite',
    registration_closed: 'error.registrationClosed',
    weak_password: 'error.weakPassword',
    email_unverified: 'error.emailUnverified',
    quota_exceeded: 'error.quotaExceeded',
    upload_failed: 'error.uploadFailed',
    unsupported_type: 'error.unsupportedType',
    file_too_large: 'error.fileTooLarge',
    document_not_ready: 'error.documentNotReady',
    encrypted: 'error.encrypted',
    password_required: 'error.passwordRequired',
    signature_confirmation_required: 'error.signatureConfirmationRequired',
    job_not_ready: 'error.jobNotReady',
    invalid_password: 'error.invalidPassword',
    mfa_required: 'error.mfaRequired',
    totp_already_enabled: 'error.totpAlreadyEnabled',
    session_expired: 'error.sessionExpired',
    tool_missing: 'error.toolMissing',
    processing_failed: 'error.processingFailed',
    document_error: 'error.documentError',
    too_many_jobs: 'error.tooManyJobs',
    rate_limited: 'error.rateLimited',
    not_encrypted: 'error.encrypted',
    invalid_token: 'error.invalidLink',
    invalid_code: 'error.invalidCode',
    mfa_locked: 'error.mfaLocked',
    bundle_too_large: 'error.bundleTooLarge',
    invalid_input: 'error.invalidInput',
    folder_exists: 'error.folderExists',
    share_limit: 'error.shareLimit',
    feature_disabled: 'error.featureDisabled',
    invalid_share_password: 'error.sharePassword',
    invalid_download_limit: 'share.invalidLimit',
    share_not_found: 'sharePage.notFound',
    share_expired: 'sharePage.expired',
    share_exhausted: 'sharePage.exhausted',
    csrf_failed: 'error.sessionExpired',
    authentication_required: 'error.unauthorized',
    forbidden: 'error.forbidden',
    not_found: 'error.notFound',
  };
  if (code && mapped[code]) return t(mapped[code]);
  if (code === 'network_error') return t('error.network');
  if (error instanceof Error && error.message) return error.message;
  if (
    error &&
    typeof error === 'object' &&
    'message' in error &&
    typeof (error as { message?: unknown }).message === 'string' &&
    (error as { message: string }).message
  )
    return (error as { message: string }).message;
  return t('error.generic');
}
