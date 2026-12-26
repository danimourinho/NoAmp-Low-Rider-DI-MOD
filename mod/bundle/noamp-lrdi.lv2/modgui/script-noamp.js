function (event, funcs) {
    // NoAmp Low Rider DI face: swaps the faceplate and layout with the revision, draws the
    // revision selector and the V2 shift readouts, and makes the selector's positions clickable.
    var icon = event.icon;
    var d = event.data;

    function showRevision(v) {
        v = Math.max(0, Math.min(2, Math.round(v)));
        d.rev = v;
        // mod-ui's event.icon is its own outer div.mod-pedal; the face's root is the one inside it
        var inner = icon.find('.mod-pedal');
        var root = inner.length ? inner.first() : icon;
        root.removeClass('rev0 rev1 rev2').addClass('rev' + v);
        icon.find('.nalr-sel').removeClass('p0 p1 p2').addClass('p' + v);
    }
    function showShift(sym, v) {
        var el = icon.find('.nalr-val-' + sym);
        if (Math.round(v) == 1) el.addClass('p1'); else el.removeClass('p1');
    }

    if (event.type == 'start') {
        var vals = {};
        for (var i = 0; i < event.ports.length; i++) vals[event.ports[i].symbol] = event.ports[i].value;
        showRevision(vals.revision || 0);
        showShift('mid_shift', vals.mid_shift || 0);
        showShift('bass_shift', vals.bass_shift || 0);
        d.lastTouch = 0;
        icon.find('[nalr-rev]').each(function () {
            var zone = jQuery(this);
            var pick = function (e) {
                var now = Date.now();
                if (e.type == 'touchstart') d.lastTouch = now;
                else if (now - d.lastTouch < 1000) return false;
                e.preventDefault();
                e.stopPropagation();
                var v = parseInt(zone.attr('nalr-val'), 10);
                funcs.set_port_value('revision', v);
                showRevision(v);
                return false;
            };
            zone.on('mousedown', pick);
            zone.on('touchstart', pick);
        });
    } else if (event.type == 'change') {
        if (event.symbol == 'revision') showRevision(event.value);
        else if (event.symbol == 'mid_shift' || event.symbol == 'bass_shift') showShift(event.symbol, event.value);
    }
}
