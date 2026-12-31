import { useEffect, useRef, useState, type ReactNode } from 'react';
import Link from '@docusaurus/Link';
import Layout from '@theme/Layout';
import styles from './index.module.css';

const shots = [
  ['forest-electric', 'Forest stage'],
  ['winter-jump', 'Winter stage'],
  ['harbour', 'Harbour streets'],
  ['ridge-4x4', 'Ridge 4x4 course'],
  ['downs-v12', 'Downs circuit'],
  ['grand-prix', 'Grand Prix circuit'],
];

// Seven of the engines, out of the game (tools/site-sounds). Fetched when asked for
const engines = [
  ['i4_na', 'Four in line', 'hatch'],
  ['flat4_turbo_unequal', 'Flat four, turbo', 'rally'],
  ['v8_crossplane', 'Cross-plane V8', 'muscle'],
  ['v8_flatplane', 'Flat-plane V8', 'supercar'],
  ['v12', 'V12', 'tourer'],
  ['formula_v10', 'V10', 'single-seater'],
  ['vtwin', 'V-twin', 'roadster-vtwin'],
];

function Engines(): ReactNode {
  const [on, setOn] = useState('');
  const sound = useRef<HTMLAudioElement | null>(null);
  useEffect(() => () => sound.current?.pause(), []);
  const press = (file: string) => {
    sound.current?.pause();
    if (on === file) return setOn('');
    const a = new Audio(`/sound/${file}.mp3`);
    const over = () => setOn((now) => (sound.current === a ? '' : now));
    a.onended = over;
    a.onerror = over;
    sound.current = a;
    setOn(file);
    a.play().catch(over);
  };
  return (
    <section className={styles.engines}>
      <h2>Hear an engine</h2>
      <p>Each is worked out from its geometry, as in the game. All are set to the same loudness here; in the game they are not.</p>
      <div>
        {engines.map(([file, name, car]) => (
          <button key={file} type="button" aria-pressed={on === file} onClick={() => press(file)}>
            <img src={`/img/cars/${car}.jpg`} alt="" loading="lazy" />
            <span>{name}</span>
          </button>
        ))}
      </div>
    </section>
  );
}

// The trailer: a picture of ours until it is clicked, so that nothing is asked of YouTube before
function Trailer(): ReactNode {
  const [on, setOn] = useState(false);
  return (
    <section className={styles.trailer}>
      {on ? (
        <iframe
          src="https://www.youtube-nocookie.com/embed/4RURgQXLcxw?autoplay=1&rel=0"
          title="Cold Intake, the trailer"
          allow="autoplay; encrypted-media; picture-in-picture; fullscreen"
          referrerPolicy="strict-origin-when-cross-origin"
          allowFullScreen
        />
      ) : (
        <button type="button" onClick={() => setOn(true)} aria-label="Play the trailer, two minutes, from YouTube">
          <img src="/img/trailer.jpg" alt="" loading="lazy" width="1280" height="720" />
          <span>Watch the trailer</span>
        </button>
      )}
      <p>
        <a href="https://youtu.be/4RURgQXLcxw">Watch on YouTube</a>
      </p>
    </section>
  );
}

export default function Home(): ReactNode {
  return (
    <Layout title="A racing game" description="A free racing game whose engines are worked out from their geometry. Play it in your browser.">
      <header className={styles.hero}>
        <div className={styles.words}>
          <img className={styles.logo} src="/img/logo.svg" alt="" width="2448" height="1200" />
          <h1>Cold Intake</h1>
          <p>A racing game in which no engine is a recording. Each is worked out from its pistons and pipes, as you drive it.</p>
          <div className={styles.buttons}>
            <Link className="button button--primary button--lg" to="pathname:///play/index.html">
              Play in your browser
            </Link>
            <Link className={`button button--lg ${styles.quiet}`} to="https://github.com/chalkwalk/cold-intake/releases">
              Download
            </Link>
            <Link className={`button button--lg ${styles.quiet}`} to="/docs/intro">
              How to drive
            </Link>
          </div>
          <small>Free and open. About 70 MB in the browser. Downloads for Windows, Mac (Apple chip) and Linux.</small>
        </div>
      </header>
      <main>
        <Engines />
        <Trailer />
        <div className={styles.shots}>
          {shots.map(([file, name]) => (
            <figure key={file}>
              <img src={`/img/${file}.jpg`} alt={`${name}, in the game`} loading="lazy" />
              <figcaption>{name}</figcaption>
            </figure>
          ))}
        </div>
      </main>
    </Layout>
  );
}
