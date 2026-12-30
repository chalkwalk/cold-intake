import type { ReactNode } from 'react';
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
            <Link className={`button button--lg ${styles.quiet}`} to="/docs/intro">
              How to drive
            </Link>
          </div>
          <small>Free and open. About 70 MB. Best on a computer.</small>
        </div>
      </header>
      <main className={styles.shots}>
        {shots.map(([file, name]) => (
          <figure key={file}>
            <img src={`/img/${file}.jpg`} alt={`${name}, in the game`} loading="lazy" />
            <figcaption>{name}</figcaption>
          </figure>
        ))}
      </main>
    </Layout>
  );
}
