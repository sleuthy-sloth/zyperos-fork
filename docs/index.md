# ZyperOS developer docs

<section class="hero">
<div>
<h1>Build for ZyperOS</h1>
<p class="lead">Change the system itself, bring ZyperOS to a new handheld, or find out how it works. Each page here answers one question, and a check holds every file, every command and every link that a page names.</p>
<div class="hero-go">
<a class="btn go" href="contributing/start-here.md">Run it on your computer</a>
<a class="btn alt" href="system/start.md">See how it works</a>
</div>
<p class="hero-note">On a Mac or Linux. You need no handheld.</p>
</div>
</section>

<section>
<h2>What do you want to do?</h2>
<p class="sub">Each path starts at a page that needs nothing before it.</p>
<ul class="paths">
<li><a href="contributing/start-here.md"><img src="/pixel/icons/laptop.png" alt="" width="40" height="40"><div><b>Change ZyperOS</b><span>Run the launcher in a window on your computer, change something, pick an item on the Board, and open a pull request.</span></div><div class="first">Starts with<em>Start here</em></div></a></li>
<li><a href="porting/before-you-start.md"><img src="/pixel/icons/handheld.png" alt="" width="40" height="40"><div><b>Bring ZyperOS to a new handheld</b><span>From the name of its chip to a release with your handheld in it: what to collect, the order of the work, and what proves each step.</span></div><div class="first">Starts with<em>Before you start</em></div></a></li>
<li><div class="soon"><img src="/pixel/icons/pad.png" alt="" width="40" height="40"><div><b>Make an app or a game</b><span>Write it with the app SDK, try it on your computer as each handheld, and send it to the store.</span></div><div class="first">Opens with<em>ZyperOS 1.1.3</em></div></div></li>
<li><a href="https://zyperos.com/board"><img src="/pixel/icons/users.png" alt="" width="40" height="40"><div><b>Report a problem or test a build</b><span>Post what broke, with your handheld and your version. A test build has its tests there too.</span></div><div class="first">Starts with<em>The ZyperOS Board</em></div></a></li>
</ul>
</section>

<section>
<h2>Look something up</h2>
<ul class="refs">
<li><a href="system/parts.md"><img src="/pixel/icons/chip.png" alt="" width="40" height="40"><b>The parts</b><span>What runs on the handheld, and what each folder of the repository is.</span><span class="n">How ZyperOS works</span></a></li>
<li><a href="system/start.md"><img src="/pixel/icons/power.png" alt="" width="40" height="40"><b>From power-on to the home</b><span>Each stage of a start, and what it reads.</span><span class="n">How ZyperOS works</span></a></li>
<li><a href="system/words.md"><img src="/pixel/icons/book.png" alt="" width="40" height="40"><b>Words we use</b><span>Diatom, plastron, a slot, a shelf: what each name means here.</span><span class="n">How ZyperOS works</span></a></li>
<li><a href="contributing/find-work.md"><img src="/pixel/icons/magnifier.png" alt="" width="40" height="40"><b>Find something to do</b><span>How the Board works for a developer, from an item to a release.</span><span class="n">Contribute</span></a></li>
<li><a href="contributing/ask.md"><img src="/pixel/icons/ask.png" alt="" width="40" height="40"><b>Where to ask</b><span>The Discord's channels for development, and what to put in a question.</span><span class="n">Contribute</span></a></li>
<li><a href="contributing/test-a-build.md"><img src="/pixel/icons/flask.png" alt="" width="40" height="40"><b>Test a build</b><span>Get a test build, answer its tests from your handheld, and send your report.</span><span class="n">Contribute</span></a></li>
<li><a href="contributing/translate.md"><img src="/pixel/icons/globe.png" alt="" width="40" height="40"><b>Translate ZyperOS</b><span>Fix a translation, add a string, and see your words on a screen.</span><span class="n">Contribute</span></a></li>
<li><a href="reference/checks.md"><img src="/pixel/icons/check.png" alt="" width="40" height="40"><b>The checks</b><span>What each check holds, and which files it reads.</span><span class="n">Made from the checks' own files</span></a></li>
<li><a href="../CONTRIBUTING.md"><img src="/pixel/icons/branch.png" alt="" width="40" height="40"><b>Contributing to ZyperOS</b><span>What a pull request needs, and the rule of the root cause.</span><span class="n">The repository's own file</span></a></li>
</ul>
</section>

<section>
<h2>How these docs are made</h2>
<div class="made">
<div><h3>Beside the code</h3><p>Each page is a text file in the ZyperOS repository. A change to the code and the change to its page are one pull request. Every page has a link to its file.</p></div>
<div><h3>Held by a check</h3><p>A page that names a file, a command or another page which does not exist fails <code class="nb">make check-docs</code>. So does a reference table that is behind the code.</p></div>
<div><h3>For people and for programs</h3><p>Every page is also plain text, at the same address with <code>.md</code> at its end.</p></div>
</div>
</section>
