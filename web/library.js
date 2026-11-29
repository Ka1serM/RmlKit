addToLibrary({
    //! SDL sizes the canvas by this ratio, and a phone at 3 or more fills over twice the pixels of 2 with no difference that a reader can see.
    emscripten_get_device_pixel_ratio__proxy: 'sync',
    emscripten_get_device_pixel_ratio: () => Math.min(devicePixelRatio, 2),

    //! A phone has a coarse pointer and no fine one, and a laptop with a touch screen has both.
    rmlkit_coarse_pointer__proxy: 'sync',
    rmlkit_coarse_pointer__sig: 'i',
    rmlkit_coarse_pointer: () => matchMedia('(pointer: coarse)').matches && !matchMedia('(any-pointer: fine)').matches,

    rmlkit_choose__deps: ['$UTF8ToString'],
    rmlkit_choose__sig: 'vpp',
    rmlkit_choose: (kind, extension) => {
        Module.rmlkitChoose(UTF8ToString(kind), UTF8ToString(extension))
            .then(path => path === null ? Module.ccall('rmlkit_dialog_cancelled', null, [], [])
                                        : Module.ccall('rmlkit_dialog_chosen', null, ['string'], [path]))
            .catch(error => Module.ccall('rmlkit_dialog_error', null, ['string'], [String(error)]));
    },

    rmlkit_show_link_drag__deps: ['$UTF8ToString'],
    rmlkit_show_link_drag__sig: 'vffffp',
    rmlkit_show_link_drag: (x, y, width, height, link) => {
        Module.rmlkitShowLinkDrag(x, y, width, height, UTF8ToString(link));
    },

    rmlkit_copy_text__proxy: 'sync',
    rmlkit_copy_text__deps: ['$UTF8ToString'],
    rmlkit_copy_text__sig: 'vp',
    rmlkit_copy_text: (text) => {
        Module.rmlkitCopy(UTF8ToString(text));
    },

    //! A paste from the text menu has no browser paste event, so it asks for the clipboard, which the browser may confirm.
    rmlkit_read_paste__sig: 'v',
    rmlkit_read_paste: () => {
        if (!navigator.clipboard || !navigator.clipboard.readText) return;
        navigator.clipboard.readText()
            .then(text => Module.ccall('rmlkit_paste', null, ['string'], [text]))
            .catch(() => {});
    },

    rmlkit_hide_link_drag__sig: 'v',
    rmlkit_hide_link_drag: () => {
        Module.rmlkitHideLinkDrag();
    },

    //! The app runs a click in the next frame, after the browser event, and iOS Safari blocks a new tab then.
    rmlkit_open_link__deps: ['$UTF8ToString'],
    rmlkit_open_link__sig: 'vp',
    rmlkit_open_link: (address) => {
        const link = UTF8ToString(address);
        const opened = window.open(link, '_blank');
        if (opened === null) {
            location.assign(link);
            return;
        }
        opened.opener = null;
    },

    rmlkit_read_url_view__deps: ['$stringToNewUTF8'],
    rmlkit_read_url_view__sig: 'p',
    rmlkit_read_url_view: () => stringToNewUTF8(decodeURIComponent(location.pathname.slice(1))),

    rmlkit_push_url_view__deps: ['$UTF8ToString'],
    rmlkit_push_url_view__sig: 'vp',
    rmlkit_push_url_view: (view) => {
        const path = '/' + encodeURIComponent(UTF8ToString(view));
        if (location.pathname !== path)
            history.pushState(null, '', path);
    },

    rmlkit_listen_url_view__sig: 'v',
    rmlkit_listen_url_view: () => {
        Module.rmlkitUrlListener = () => {
            Module.ccall('rmlkit_url_view', null, ['string'], [decodeURIComponent(location.pathname.slice(1))]);
        };
        window.addEventListener('popstate', Module.rmlkitUrlListener);
    },

    rmlkit_unlisten_url_view__sig: 'v',
    rmlkit_unlisten_url_view: () => {
        window.removeEventListener('popstate', Module.rmlkitUrlListener);
        delete Module.rmlkitUrlListener;
    },
});
