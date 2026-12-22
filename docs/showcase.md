# One format for every markup language

<p><img src="showcase.assets/flow.svg" alt="BBCode, HTML, Textile, MediaWiki, reST and RTF flowing into MDP, and Markdown coming out for GitHub" width="100%"></p>

You are reading a real `.mdp` file, or the ordinary Markdown that MD++ converted it to. On the web page, the tabs switch between the two.

MDP is Markdown at its base, so every `.md` file is already a valid `.mdp`. It adds the things people leave Markdown for.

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

| Feature | In MDP | After converting to .md |
|:--|:--|:--|
| Tables, tasks, footnotes[^1] | Yes | Unchanged |
| Drawings and attachments | Inside the file | Saved in a folder beside it |
| Colour, size and font | Yes | Removed, and reported |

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

- [x] Convert MDP to ordinary Markdown
- [x] Show MDP in any web page
- [ ] Convert BBCode, HTML, Textile, MediaWiki, reStructuredText and RTF into MDP
- [ ] Edit MDP in the MD++ desktop app

## Why GitHub doesn't show it yet

GitHub decides which file types it renders, and an extension has to be in wide use before it is considered. Its [language list](https://github.com/github-linguist/linguist/blob/main/CONTRIBUTING.md) asks for about 2,000 public files first. Other large platforms are likely to wait for adoption too.

Until then there are two ways to use MDP on GitHub:

1. **Convert it.** `mdp2md notes.mdp` writes a normal `notes.md` that GitHub shows.
2. **Link to the viewer.** Paste the GitHub link of any public `.mdp` file into the box on the web page, then share the address you get.

[^1]: Like this one.

