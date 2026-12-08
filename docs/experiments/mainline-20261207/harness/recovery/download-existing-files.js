function run(argv) {
    ObjC.import('Foundation');
    const fm = $.NSFileManager.defaultManager;
    const text = $.NSString.stringWithContentsOfFileEncodingError(argv[0], $.NSUTF8StringEncoding, null);
    const paths = JSON.parse(ObjC.unwrap(text));
    if (!Array.isArray(paths) || paths.length > 64) throw Error('Unexpected inventory');
    return JSON.stringify(paths.map(function(path) {
        if (!path.startsWith('/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/')) throw Error('Outside Cara workspace');
        const url = $.NSURL.fileURLWithPath(path), error = Ref();
        return {path:path, ubiquitous:!!fm.isUbiquitousItemAtURL(url),
                accepted:!!fm.startDownloadingUbiquitousItemAtURLError(url,error)};
    }));
}
