import LegalPage from '../components/LegalPage.jsx';
import { SITE } from '../config.js';

const b = SITE.brand;
const sections = [
  { title: 'Acceptance of Terms', body: <>
    <p>By accessing or using the website, customer panel, loader or any other service provided by <strong>{b.name}</strong> (“we”, “us”, “our”), you agree to be bound by these Terms of Service. If you do not agree, you must not use our services.</p>
    <p>You must be at least 18 years old, or the age of majority in your jurisdiction, to use our services.</p></> },
  { title: 'Licenses', body: <>
    <p>We provide time-limited, non-exclusive, non-transferable licenses to use our software. A license is delivered as a key in the format <code className="mono">XXXX-XXXX-XXXX</code> and must be redeemed in the customer panel.</p>
    <ul>
      <li>Each license is bound to a single account and a single hardware ID (HWID).</li>
      <li>License duration begins upon redemption.</li>
      <li>Sharing, reselling or redistributing license keys or account credentials is prohibited.</li>
    </ul></> },
  { title: 'Accounts', body: <>
    <p>You are responsible for maintaining the confidentiality of your account credentials and for all activity that occurs under your account. Notify us immediately of any unauthorised use.</p>
    <p>You may optionally link a Discord account via Discord OAuth2. You can unlink it at any time from the customer panel.</p></> },
  { title: 'Acceptable Use', body: <>
    <p>You agree not to:</p>
    <ul>
      <li>Reverse engineer, decompile, crack or modify our software or loader.</li>
      <li>Attempt to bypass license checks, HWID binding or any security mechanism.</li>
      <li>Use our services for any unlawful purpose.</li>
      <li>Abuse, harass or threaten staff or other customers.</li>
    </ul>
    <p>Violations may result in immediate suspension or blacklisting.</p></> },
  { title: 'Third-Party Software & Risk', body: <p>Our software may interact with third-party software we do not control, and its use may violate the terms of service of third parties. <strong>You use our software entirely at your own risk.</strong> We are not responsible for any actions taken by third parties against you or your accounts.</p> },
  { title: 'Payments & Refunds', body: <p>[Describe how licenses are obtained, the applicable prices, your refund policy and any statutory withdrawal rights here.] Chargebacks without prior contact with support may result in account blacklisting.</p> },
  { title: 'Availability & Updates', body: <p>We aim for maximum availability but do not guarantee uninterrupted service. Services may be temporarily unavailable during updates or maintenance. [Describe whether and how downtime is compensated.]</p> },
  { title: 'Termination', body: <p>We may suspend or terminate your access at any time for breach of these Terms. You may stop using our services and request account deletion at any time.</p> },
  { title: 'Limitation of Liability', body: <p>To the maximum extent permitted by law, our services are provided “as is” without warranty of any kind. Our liability is limited as permitted by applicable law. [Insert jurisdiction-specific liability wording.]</p> },
  { title: 'Changes & Contact', body: <>
    <p>We may update these Terms from time to time. Material changes will be announced on our website or Discord. Continued use after changes constitutes acceptance.</p>
    <p>Contact: <strong>{b.company}</strong>, {b.address} · <a href={b.discordInvite} target="_blank" rel="noopener noreferrer" style={{ color: 'var(--primary-2)' }}>Discord support</a></p></> },
];

export default function Terms() {
  return <LegalPage title="Terms of" accent="Service" intro="Please read these terms carefully before using our services."
    notice="This document is a structural template. Replace all bracketed placeholders and have the final text reviewed by a qualified legal professional for your jurisdiction before going live." sections={sections} />;
}
