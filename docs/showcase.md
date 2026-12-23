# One format for every markup language

<p><img src="showcase.assets/flow.svg" alt="BBCode, HTML, Textile, MediaWiki, reST and RTF combine into MDP: words, style, motion and files in one file" width="100%"></p>

This page is one real `.mdp` file. The picture above, the colours and the attachments below are all inside it.

Every markup language is good at something, and each one makes you give up the rest. MDP puts them together. It is Markdown at its base, so every `.md` file is already a valid `.mdp`.

## What it adds

### Colour, size and fonts

Text can be red, large and green, highlighted or set in *another font*. Other Markdown apps show the same words without the styling.

### Drawings that move

The animated picture at the top is SVG written inside the document. There is no separate image to lose.

### Files that travel with the text

This image is packed inside the document:

![A teal to coral gradient](showcase.assets/gradient.png)

So is [a small spreadsheet](showcase.assets/data/progress.csv) you can download.

## What it keeps

Everything GitHub's Markdown does still works.

| Feature | Markdown | MDP |
|:--|:-:|:-:|
| Tables, tasks, footnotes[^1] | Yes | Yes |
| Colour, size and font | No | Yes |
| Animated drawings in the text | No | Yes |
| Images and files packed inside | No | Yes |

> [!NOTE]
> Notes, warnings and the other GitHub alerts work too.

<details><summary>Spoilers work the same way</summary>

Press the triangle to hide this again.

</details>

```cpp
// Code stays exactly as written, even <!--mdp color=red-->marks<!--/mdp-->.
int main() { return 0; }
```

## Where it stands

- [x] Show MDP in any web page
- [x] Open MDP files straight from GitHub in this viewer
- [x] Edit MDP in the MD++ desktop app
- [x] Bring BBCode, HTML, Textile, MediaWiki, reStructuredText and RTF into MDP

## Why GitHub doesn't show it yet

GitHub decides which file types it renders, and an extension has to be in wide use before it is considered. Its [language list](https://github.com/github-linguist/linguist/blob/main/CONTRIBUTING.md) asks for about 2,000 public files first. Other large platforms are likely to wait for adoption too.

Using it is what changes that. Keep your documents as `.mdp`, and link to this viewer so anyone can read them: paste the GitHub link of a public `.mdp` file into the box above and share the address you get. The renderer is free for any site to use.

[^1]: Like this one.

