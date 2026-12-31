const player = document.querySelector('#video');
if (typeof player?.showModal === 'function') {
  const trigger = document.querySelector('.art');
  trigger.setAttribute('aria-haspopup', 'dialog');
  trigger.addEventListener('click', event => {
    if (event.metaKey || event.ctrlKey || event.shiftKey || event.altKey) return;
    event.preventDefault();
    player.showModal();
    player.append(player.querySelector('template').content.cloneNode(true));
  });
  player.addEventListener('click', event => {
    if (event.target === player) player.close();
  });
  player.addEventListener('close', () => player.querySelector('iframe')?.remove());
}
