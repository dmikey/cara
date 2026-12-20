(() => {
  "use strict";

  const repository = "dmikey/cara";
  const releases = `https://github.com/${repository}/releases`;
  const checksums = "SHA256SUMS.txt";
  const nightly = /^nightly-([0-9]{8})-[a-f0-9]{12}-[1-9][0-9]*-[1-9][0-9]*$/;
  const mac = "Cara-macOS-arm64-JIT-signed.zip";
  const android = "Cara-Android-arm64-signed.apk";
  const required = [mac, mac + ".json", android, "android-signed.json", checksums];
  const packages = {
    linux: [["Cara-Linux-x86_64-OpenGL.tar.gz", "linux-build.json"]],
    windows: [["Cara-Windows-x86_64-OpenGL.zip", "windows-build.json"]],
  };
  const tagPattern = /^Cara\.RC\.\d{8}(?!00)\d{2}$/;

  function candidate(release) {
    if (!release || release.draft !== false ||
        typeof release.tag_name !== "string" ||
        !(tagPattern.test(release.tag_name) || nightly.test(release.tag_name)) || !Array.isArray(release.assets)) {
      return null;
    }
    const assets = new Set(release.assets.filter((asset) =>
      asset && asset.state === "uploaded" && asset.size > 0 &&
      /^sha256:[a-f0-9]{64}$/.test(asset.digest)
    ).map((asset) => asset.name));
    return assets.has(checksums) ? { tag: release.tag_name, assets, published: Date.parse(release.published_at), prerelease: release.prerelease } : null;
  }

  // The publisher verifies signatures and hashes before making the release public.
  // Advance both buttons together. A partially uploaded run must never mix builds.
  function updateNightly(candidates) {
    const latest = candidates.filter(r => nightly.test(r.tag) && r.prerelease === true &&
      Number.isFinite(r.published) && required.every(name => r.assets.has(name)))
      .sort((a, b) => b.published - a.published)[0];
    if (!latest) return;
    const anchor = document.getElementById("candidate-mac-notes");
    if (latest.published <= Date.parse(anchor.dataset.published)) return;
    const stamp = nightly.exec(latest.tag)[1];
    const date = new Date(stamp.slice(0,4) + "-" + stamp.slice(4,6) + "-" + stamp.slice(6) + "T00:00:00Z");
    if (!Number.isFinite(date.getTime())) return;
    const label = date.toLocaleDateString("en-US", {
      year: "numeric", month: "short", day: "numeric", timeZone: "UTC",
    });
    const base = releases + "/download/" + latest.tag;
    for (const [platform, file] of Object.entries({ mac, android })) {
      const id = "candidate-" + platform;
      const notes = document.getElementById(id + "-notes");
      document.getElementById(id).href = base + "/" + file;
      document.getElementById(id + "-checksum").href = base + "/" + checksums;
      notes.href = releases + "/tag/" + latest.tag;
      notes.textContent = "Nightly · " + label;
      notes.dataset.published = new Date(latest.published).toISOString();
    }
  }

  function updateDownloads(candidates) {
    for (const [platform, choices] of Object.entries(packages)) {
      const notes = document.getElementById(`candidate-${platform}-notes`);
      // Never regress below the checked-in, public fallback.
      const fallback = notes.textContent.trim();
      const minimum = tagPattern.test(fallback) ? fallback : "";
      for (const release of candidates) {
        if (release.tag < minimum) break;
        const choice = choices.find(([asset, receipt]) =>
          release.assets.has(asset) && release.assets.has(receipt));
        if (!choice) continue;
        const base = `${releases}/download/${release.tag}`;
        document.getElementById(`candidate-${platform}`).href = `${base}/${choice[0]}`;
        document.getElementById(`candidate-${platform}-checksum`).href = `${base}/${checksums}`;
        notes.href = `${releases}/tag/${release.tag}`;
        notes.textContent = release.tag;
        document.getElementById(`candidate-${platform}-row`).hidden = false;
        break;
      }
    }
  }

  fetch(`https://api.github.com/repos/${repository}/releases?per_page=100`, {
    credentials: "omit", cache: "no-cache",
  }).then((response) => response.ok ? response.json() : []).then((items) => {
    if (!Array.isArray(items)) return;
    const candidates = items.map(candidate).filter(Boolean);
    updateNightly(candidates);
    updateDownloads(candidates.filter(r => tagPattern.test(r.tag))
      .sort((a, b) => b.tag.localeCompare(a.tag)));
  }).catch(() => {
    // Preserve verified static links if GitHub is unavailable or rate-limited.
  });
})();
