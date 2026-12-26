/** What every document says about itself. */
export interface MdpInfo {
  /** What the document says it is, such as "webpage"; often empty. */
  type: string;
  /** The version of the format it states; 0 if it states none. */
  version: number;
  /** Problems found, one line for people each. */
  warnings: string[];
  simplified: string[];
}

export interface ConvertedMdp {
  markdown: string;
  /** Packed files by path. The Markdown links them in the folder document.assets. */
  assets: Map<string, Uint8Array>;
  /** What ordinary Markdown cannot say and was dropped. */
  simplified: string[];
  warnings: string[];
}
/** Converts .mdp text to ordinary Markdown. */
export function convertMdp(text: string): Promise<ConvertedMdp>;

export interface HtmlOptions {
  /** Where the document is. Relative links and pictures start from it. */
  baseUrl?: string;
  /** Link packed files as this and their path instead of putting them into the HTML. */
  assetPrefix?: string;
  /** Load pictures from other sites, which tells them that the document was opened. */
  pictures?: boolean;
}
export interface MdpHtml extends MdpInfo {
  /** Safe to put in a page. */
  html: string;
  /** Styles, forms, scripts and the like were left out. renderMdp can show them. */
  usesFullHtml: boolean;
  hasWebPictures: boolean;
  /** The language it is also a file in, such as "ini"; often empty. */
  language: string;
  assets: Map<string, Uint8Array>;
}
/** Renders to a string of safe HTML. Works without a browser. */
export function renderToHtml(text: string, options?: HtmlOptions): Promise<MdpHtml>;

export interface RenderOptions {
  baseUrl?: string;
  pictures?: boolean;
  /** Run the document's scripts, sealed and without a network. Ask the reader first. */
  scripts?: boolean;
  /** Where the two mdp-frame files are, if not beside the renderer. */
  frames?: string;
  /** Where to start, 0 to 1. */
  position?: number;
  onPosition?(position: number): void;
  onLink?(address: string, scriptsAreRunning: boolean): void;
  /** false leaves formulas and diagrams as text. Drawing needs mdp-draw.html, mathjax.js and mermaid.js beside the renderer; they are in the repository's docs folder. */
  draw?: boolean;
}
export interface RenderedMdp extends Partial<MdpInfo> {
  fragment: DocumentFragment;
  /** Shown whole, in a sealed frame. */
  framed?: boolean;
  hasScripts?: boolean;
  hasWebPictures: boolean;
  send?(message: unknown): void;
  selection?(): Promise<string>;
  /** Call once the fragment is no longer shown. */
  dispose(): void;
}
/** Renders for a page. Browsers only. */
export function renderMdp(text: string, options?: RenderOptions): Promise<RenderedMdp>;
/** Draws the formulas and diagrams in a page made by renderToHtml, or in part of one. Browsers only. */
export function drawIn(root: Element, options?: { frames?: string }): Promise<void>;
/** Shows an HTML file in the same sealed frame. Browsers only. */
export function renderHtml(html: string, options?: RenderOptions): Promise<RenderedMdp>;
