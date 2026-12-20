const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");
const vm = require("node:vm");
const read = (name) => fs.readFileSync(path.join(__dirname, "..", name), "utf8");
const js = read("assets/release-downloads.js");
const html = read("index.html");
const mac = "Cara-macOS-arm64-JIT-signed.zip";
const android = "Cara-Android-arm64-signed.apk";
const files = [mac, mac + ".json", android, "android-signed.json", "SHA256SUMS.txt"];
const base = "https://github.com/dmikey/cara/releases/";
const release = (tag_name, published_at, names = files) => ({
  tag_name, published_at, prerelease: true, draft: false,
  assets: names.map(name => ({name, state:"uploaded", size:10, digest:"sha256:" + "a".repeat(64)})),
});

async function run(items, ok = true) {
  const nodes = new Map();
  for (const [, id, attrs, label] of html.matchAll(/id="(candidate-[^"]+)"([^>]*)>([^<]*)/g)) {
    nodes.set(id, {
      href: attrs.match(/href="([^"]+)"/)?.[1], textContent: label,
      dataset: {published: attrs.match(/data-published="([^"]+)"/)?.[1]},
      hidden: attrs.includes("hidden")
    });
  }
  vm.runInNewContext(js, {
    document: {getElementById: id => nodes.get(id)},
    fetch: async () => ({ok, json: async () => items})
  });
  await new Promise(resolve => setImmediate(resolve));
  return nodes;
}

function check(nodes, tag) {
  for (const [platform, file] of Object.entries({mac, android})) {
    const id = "candidate-" + platform;
    assert.equal(nodes.get(id).href, base + "download/" + tag + "/" + file);
    assert.equal(nodes.get(id + "-checksum").href, base + "download/" + tag + "/SHA256SUMS.txt");
    assert.equal(nodes.get(id + "-notes").href, base + "tag/" + tag);
    assert.match(nodes.get(id + "-notes").textContent, /^Nightly · /);
  }
}

(async () => {
  const original = await run([]);
  const fallback = original.get("candidate-mac-notes").href.split("/").pop();
  assert.match(fallback, /^nightly-\d{8}-[0-9a-f]{12}-\d+-\d+$/);
  assert.ok(Number.isFinite(Date.parse(original.get("candidate-mac-notes").dataset.published)));
  check(original, fallback);
  const first = release("nightly-20990101-ffffffffffff-99-1", "2099-01-01T01:00:00Z");
  const next = release("nightly-20990101-aaaaaaaaaaaa-100-2", "2099-01-01T02:00:00Z");
  const later = release("nightly-20990102-cccccccccccc-101-1", "2099-01-02T00:00:00Z");
  const invalid = [
    {...later, draft:true}, {...later, prerelease:false}, {...later, published_at:null},
    {...later, tag_name:"nightly-20990102-../../bad"},
    {...later, tag_name:"Cara.RC.2099010201"},
    ...files.map(f => ({...later, assets:later.assets.filter(a => a.name !== f)})),
    ...[{digest:null}, {size:0}, {state:"pending"}].map(change =>
      ({...later, assets:[{...later.assets[0], ...change}, ...later.assets.slice(1)]})),
  ];
  check(await run([...invalid, {...first, published_at:"2020-01-01T00:00:00Z"}]), fallback);
  check(await run([next], false), fallback);
  check(await run([first, ...invalid, next]), next.tag_name);
  const fresh = await run([next, later, first]);
  check(fresh, later.tag_name);
  assert.equal(fresh.get("candidate-mac-notes").textContent, "Nightly · Jan 2, 2099");
  assert.equal(fresh.get("candidate-linux-row").hidden, true);
  const linux = "Cara-Linux-x86_64-OpenGL.tar.gz";
  const rc = release("Cara.RC.2099010201", later.published_at, [linux,"linux-build.json","SHA256SUMS.txt"]);
  const desktop = await run([rc, next]);
  check(desktop, next.tag_name);
  assert.equal(desktop.get("candidate-linux-row").hidden, false);
  assert.equal(desktop.get("candidate-linux").href, base + "download/" + rc.tag_name + "/" + linux);
  console.log("PASS signed nightly links, reruns, fallback, incomplete releases and desktop RC links");
})().catch(error => {console.error(error); process.exitCode = 1;});
